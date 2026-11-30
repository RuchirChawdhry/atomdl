#include "UiMailbox.h"
#include <stdexcept>
#include <string>

namespace ipc
{
UiMailbox::~UiMailbox()
{
    Close();
}

void UiMailbox::Open(const wchar_t* name, DWORD capacity)
{
    buffer.resize(capacity);
    receiver = CreateMailslotW(name, capacity, MAILSLOT_WAIT_FOREVER, nullptr);
    if (receiver == INVALID_HANDLE_VALUE)
        throw std::runtime_error("CreateMailslotW UI: " + std::to_string(GetLastError()));
    Arm();
}

void UiMailbox::Arm()
{
    operation = {};
    operation.hEvent = reinterpret_cast<HANDLE>(this);
    ready = false;
    pending = true;
    ReadFileEx(receiver, buffer.data(), static_cast<DWORD>(buffer.size()), &operation, Complete);
}

VOID CALLBACK UiMailbox::Complete(DWORD, DWORD bytes, LPOVERLAPPED overlapped)
{
    auto& self = *reinterpret_cast<UiMailbox*>(overlapped->hEvent);
    self.length = bytes;
    self.pending = false;
    self.ready = true;
}

std::span<const std::byte> UiMailbox::TakeView()
{
    ready = false;
    return {buffer.data(), length};
}

void UiMailbox::Close()
{
    if (receiver == INVALID_HANDLE_VALUE)
        return;
    if (pending)
    {
        CancelIoEx(receiver, &operation);
        // APC delivery, not just kernel I/O completion, ends the lifetime of
        // the OVERLAPPED and its owning buffer. Drain on the issuing thread.
        while (pending)
            SleepEx(INFINITE, TRUE);
    }
    CloseHandle(receiver);
    receiver = INVALID_HANDLE_VALUE;
    ready = false;
}
}
