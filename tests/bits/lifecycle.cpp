#include "HttpServer.h"
#include "BitsJob.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <iostream>

int main()
{
    try
    {
        HttpServer server(8 * 1024 * 1024, 15);
        const TestDirectory directory(L"bits-lifecycle");
        bits::Manager manager;
        bits::Job job = bits::Job::Create(manager, L"AtomDL lifecycle experiment", server.Url(),
            directory.path / L"payload.bin", BG_JOB_PRIORITY_FOREGROUND, true);
        try
        {
            Require(job.State() == BG_JOB_STATE_SUSPENDED, "New job suspended");
            const GUID id = job.Id();
            bits::Job reopened = bits::Job::Get(manager, id);
            Require(IsEqualGUID(reopened.Id(), id), "Reopen GUID");
            const auto files = reopened.Files();
            Require(files.size() == 1 && files[0].remote == server.Url() &&
                files[0].local == (directory.path / L"payload.bin").wstring(), "File enumeration");
            const auto jobs = bits::Job::Enumerate(manager);
            Require(std::any_of(jobs.begin(), jobs.end(), [&id](const bits::Job& item)
                { return IsEqualGUID(item.Id(), id); }), "Job enumeration");
            job.Resume();
            job.Suspend();
            Require(job.State() == BG_JOB_STATE_SUSPENDED, "Suspend");
            job.SetPriority(BG_JOB_PRIORITY_HIGH);
            const bits::Job::Metadata metadata = job.Inspect();
            Require(metadata.state == BG_JOB_STATE_SUSPENDED &&
                metadata.priority == BG_JOB_PRIORITY_HIGH && metadata.progress.FilesTotal == 1,
                "Native job metadata");
            job.Cancel();
            Require(!std::filesystem::exists(directory.path / L"payload.bin"), "Cancelled file absent");
            std::cout << "create_suspend_resume_priority_cancel=passed enumeration=passed guid_reopen=passed metadata=passed\n";
        }
        catch (...) { job.Native()->Cancel(); throw; }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
