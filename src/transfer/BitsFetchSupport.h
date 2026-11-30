#pragma once
#include "BitsManager.h"
#include <bits10_1.h>
#include <atomic>
#include <memory>
#include <stop_token>
#include <stdexcept>
#include <filesystem>
#include <algorithm>
#include <span>
#include <array>
#include <system_error>
#include <cstdint>

namespace transfer::detail
{
struct TemporaryFile
{
    std::filesystem::path directory, path;
    TemporaryFile()
    {
        GUID id{};
        bits::Check(CoCreateGuid(&id), "Create temporary directory identifier");
        wchar_t name[40]{};
        if (!StringFromGUID2(id, name, _countof(name)))
            throw std::runtime_error("Format temporary directory identifier");
        directory = std::filesystem::temp_directory_path() / (std::wstring(L"AtomDL-") + name);
        // Reserve the directory atomically and retain ownership until the BITS job
        // is cancelled or completed. Never release a generated filename for reuse.
        if (!std::filesystem::create_directory(directory))
            throw std::runtime_error("Reserve unique BITS directory");
        path = directory / L"payload.bin";
    }
    ~TemporaryFile() { std::error_code error; std::filesystem::remove_all(directory, error); }
};
struct ScopedJob
{
    Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
    bool completed = false;
    ~ScopedJob() { if (job && !completed) job->Cancel(); }
};

class Event final
{
public:
    explicit Event(bool manual = false) : value(CreateEventW(nullptr, manual, FALSE, nullptr))
    { if (!value) throw std::runtime_error("Create BITS event"); }
    ~Event() { CloseHandle(value); }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    HANDLE value;
};

struct Notifications
{
    Event changed;
    std::atomic<unsigned> terminal{0}, ranges{0};
};

class Notify final : public IBackgroundCopyCallback3
{
public:
    explicit Notify(std::shared_ptr<Notifications> state) : state(std::move(state)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** result) override
    {
        if (!result) return E_POINTER;
        *result = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IBackgroundCopyCallback) &&
            iid != __uuidof(IBackgroundCopyCallback2) && iid != __uuidof(IBackgroundCopyCallback3))
            return E_NOINTERFACE;
        *result = static_cast<IBackgroundCopyCallback3*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --references;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE JobTransferred(IBackgroundCopyJob*) override { ++state->terminal; SetEvent(state->changed.value); return S_OK; }
    HRESULT STDMETHODCALLTYPE JobError(IBackgroundCopyJob*, IBackgroundCopyError*) override { ++state->terminal; SetEvent(state->changed.value); return S_OK; }
    HRESULT STDMETHODCALLTYPE JobModification(IBackgroundCopyJob*, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FileTransferred(IBackgroundCopyJob*, IBackgroundCopyFile*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FileRangesTransferred(IBackgroundCopyJob*, IBackgroundCopyFile*, DWORD,
        const BG_FILE_RANGE*) override { ++state->ranges; SetEvent(state->changed.value); return S_OK; }
private:
    std::atomic<ULONG> references{1};
    std::shared_ptr<Notifications> state;
};

class Subscription final
{
public:
    explicit Subscription(IBackgroundCopyJob* job, bool ranges = false)
        : job(job), state(std::make_shared<Notifications>())
    {
        callback.Attach(new Notify(state));
        bits::Check(job->SetNotifyInterface(callback.Get()), "Set BITS callback");
        const HRESULT hr = job->SetNotifyFlags(BG_NOTIFY_JOB_TRANSFERRED | BG_NOTIFY_JOB_ERROR |
            (ranges ? BG_NOTIFY_FILE_RANGES_TRANSFERRED : 0));
        if (FAILED(hr))
        {
            job->SetNotifyInterface(nullptr);
            bits::Check(hr, "Set BITS notification flags");
        }
    }
    ~Subscription() { job->SetNotifyInterface(nullptr); }
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;
    IBackgroundCopyJob* job;
    std::shared_ptr<Notifications> state;
private:
    Microsoft::WRL::ComPtr<IBackgroundCopyCallback3> callback;
};

inline void ThrowJobError(IBackgroundCopyJob* job, BG_JOB_STATE state)
{
    if (state == BG_JOB_STATE_ERROR || state == BG_JOB_STATE_TRANSIENT_ERROR)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyError> error;
        BG_ERROR_CONTEXT context{};
        HRESULT code{};
        bits::Check(job->GetError(error.GetAddressOf()), "Get BITS error");
        bits::Check(error->GetError(&context, &code), "Get native BITS error");
        throw bits::Error(code, state == BG_JOB_STATE_ERROR ? "BITS transfer" : "BITS transient transfer timeout");
    }
    throw std::runtime_error("BITS transfer timed out in state " + std::to_string(state));
}

inline bool WaitChange(const Notifications& state, HANDLE cancellation, ULONGLONG deadline)
{
    const auto now = GetTickCount64();
    const DWORD remaining = now >= deadline ? 0 : static_cast<DWORD>((std::min)(deadline - now, ULONGLONG{MAXDWORD - 1}));
    HANDLE handles[] = {cancellation, state.changed.value};
    const DWORD result = WaitForMultipleObjects(2, handles, FALSE, remaining);
    if (result == WAIT_OBJECT_0) throw std::runtime_error("BITS request cancelled");
    if (result == WAIT_OBJECT_0 + 1) return true;
    if (result == WAIT_TIMEOUT) return false;
    throw std::runtime_error("Wait for BITS notification");
}

inline std::filesystem::path TemporaryName(IBackgroundCopyFile* file)
{
    Microsoft::WRL::ComPtr<IBackgroundCopyFile3> native;
    bits::Check(file->QueryInterface(IID_PPV_ARGS(native.GetAddressOf())), "BITS File3");
    LPWSTR name = nullptr;
    bits::Check(native->GetTemporaryName(&name), "GetTemporaryName");
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(name, CoTaskMemFree);
    return std::filesystem::path(name);
}

class ReadHandle final
{
public:
    explicit ReadHandle(const std::filesystem::path& path)
        : handle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr))
    {
        if (handle == INVALID_HANDLE_VALUE) Fail("Open BITS data");
    }
    ~ReadHandle() { CloseHandle(handle); }
    ReadHandle(const ReadHandle&) = delete;
    ReadHandle& operator=(const ReadHandle&) = delete;
    std::uint64_t Size() const
    {
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(handle, &size)) Fail("Get BITS data size");
        return static_cast<std::uint64_t>(size.QuadPart);
    }
    template<class Sink> void Read(std::uint64_t offset, std::uint64_t length, const Sink& sink)
    {
        LARGE_INTEGER position{};
        position.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(handle, position, nullptr, FILE_BEGIN)) Fail("Seek BITS data");
        std::array<char, 65536> buffer{};
        while (length)
        {
            const DWORD desired = static_cast<DWORD>((std::min)(length, static_cast<std::uint64_t>(buffer.size())));
            DWORD actual = 0;
            if (!ReadFile(handle, buffer.data(), desired, &actual, nullptr)) Fail("Read BITS data");
            if (!actual) throw std::runtime_error("Unexpected end of BITS data");
            sink(std::span<const char>(buffer.data(), actual));
            length -= actual;
        }
    }
private:
    HANDLE handle;
    [[noreturn]] static void Fail(const char* operation)
    {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
    }
};

inline Microsoft::WRL::ComPtr<IBackgroundCopyFile> FirstFile(IBackgroundCopyJob* job)
{
    Microsoft::WRL::ComPtr<IEnumBackgroundCopyFiles> files;
    bits::Check(job->EnumFiles(files.GetAddressOf()), "EnumFiles");
    Microsoft::WRL::ComPtr<IBackgroundCopyFile> file;
    ULONG count = 0;
    bits::Check(files->Next(1, file.GetAddressOf(), &count), "Get first BITS file");
    if (count != 1) throw std::runtime_error("BITS job has no file");
    return file;
}
}
