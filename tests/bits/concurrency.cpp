#include "BitsTest.h"

int main()
{
    try
    {
        HttpServer server(8 * 1024 * 1024, 15);
        const TestDirectory directory(L"bits-concurrency");
        bits::Manager manager;
        TestJob first(manager, server.Url(), directory.path / L"first.bin");
        TestJob second(manager, server.Url(), directory.path / L"second.bin");
        TestJob background(manager, server.Url(), directory.path / L"background.bin", BG_JOB_PRIORITY_HIGH);
        const auto start = std::chrono::steady_clock::now();
        first.job.Resume();
        second.job.Resume();
        background.job.Resume();
        Require(WaitTransferred(first.job, 30000) && WaitTransferred(second.job, 30000), "Foreground jobs");
        first.job.Complete();
        second.job.Complete();
        Verify(first.path, server.Payload());
        Verify(second.path, server.Payload());
        Require(server.peakGets >= 2, "Overlapping foreground GETs");
        const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        const bool backgroundFinished = WaitTransferred(background.job, 15000);
        if (backgroundFinished)
        {
            background.job.Complete();
            Verify(background.path, server.Payload());
        }
        std::cout << "bits_concurrency=passed peak_gets=" << server.peakGets.load()
            << " foreground_ms=" << elapsed << " background_finished=" << backgroundFinished << '\n';
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
