#include "BitsTest.h"

int main()
{
    try
    {
        HttpServer server(8 * 1024 * 1024, 5);
        const TestDirectory directory(L"bits-interrupt");
        bits::Manager manager;
        TestJob test(manager, server.Url(L"/interrupt"), directory.path / L"payload.bin");
        bits::Check(test.job.Native()->SetMinimumRetryDelay(5), "Minimum retry delay");
        bits::Check(test.job.Native()->SetNoProgressTimeout(90), "No-progress timeout");
        const auto start = std::chrono::steady_clock::now();
        test.job.Resume();
        Require(WaitTransferred(test.job, 90000), "Automatic retry after truncated response");
        Require(server.interruptions == 1 && server.gets >= 2, "Controlled interruption and second request");
        test.job.Complete();
        Verify(test.path, server.Payload());
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << "bits_interruption=passed range_requests=" << server.ranges.load()
            << " get_requests=" << server.gets.load() << " elapsed_ms=" << ms << '\n';
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
