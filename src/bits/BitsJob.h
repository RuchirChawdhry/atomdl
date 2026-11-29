#pragma once
#include "BitsManager.h"
#include <filesystem>
#include <vector>
#include <optional>

namespace bits
{
class Job final
{
public:
    static Job Create(Manager& manager, const std::wstring& name,
        const std::wstring& url, const std::filesystem::path& destination,
        BG_JOB_PRIORITY priority = BG_JOB_PRIORITY_FOREGROUND, bool noProxy = false);

    static Job Get(Manager& manager, const GUID& id);
    static std::vector<Job> Enumerate(Manager& manager);
    struct File { std::wstring remote; std::wstring local; BG_FILE_PROGRESS progress{}; };
    std::vector<File> Files() const;
    std::wstring Name() const;
    void Resume();
    void Suspend();
    void Cancel();
    void Complete();
    void SetPriority(BG_JOB_PRIORITY priority);
    struct Metadata
    {
        BG_JOB_STATE state{};
        BG_JOB_PROGRESS progress{};
        BG_JOB_TIMES times{};
        BG_JOB_PRIORITY priority{};
        ULONG errorCount = 0;
        BG_ERROR_CONTEXT errorContext{};
        HRESULT error = S_OK;
        std::wstring errorDescription;
    };
    Metadata Inspect() const;
    std::wstring Details() const;
    GUID Id() const;
    BG_JOB_STATE State() const;
    IBackgroundCopyJob* Native() const { return job.Get(); }

private:
    explicit Job(Microsoft::WRL::ComPtr<IBackgroundCopyJob> value) : job(std::move(value)) {}
    Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
};
}
