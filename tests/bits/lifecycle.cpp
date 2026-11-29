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
            job.Resume();
            job.Suspend();
            Require(job.State() == BG_JOB_STATE_SUSPENDED, "Suspend");
            job.SetPriority(BG_JOB_PRIORITY_HIGH);
            job.Cancel();
            Require(!std::filesystem::exists(directory.path / L"payload.bin"), "Cancelled file absent");
            std::cout << "create_suspend_resume_priority_cancel=passed\n";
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
