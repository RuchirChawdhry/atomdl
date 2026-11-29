#include "EsentInstance.h"
#include "EsentError.h"
#include "TestDirectory.h"
#include <chrono>
#include <iostream>

int main()
{
    try
    {
        const TestDirectory directory(L"lifecycle");
        const std::filesystem::path previous = std::filesystem::current_path();
        std::filesystem::current_path(directory.path);
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        EsentInstance engine;
        engine.Start();
        const std::chrono::steady_clock::time_point initialized = std::chrono::steady_clock::now();

        JET_SESID session = JET_sesidNil;
        CheckJet(JetBeginSessionW(engine.Handle(), &session, nullptr, nullptr), "JetBeginSession");
        CheckJet(JetEndSession(session, 0), "JetEndSession");
        engine.Stop();
        const std::chrono::steady_clock::time_point stopped = std::chrono::steady_clock::now();

        std::filesystem::current_path(previous);
        std::cout << "init_ms=" << std::chrono::duration<double, std::milli>(initialized - start).count()
                  << " session_and_term_ms=" << std::chrono::duration<double, std::milli>(stopped - initialized).count()
                  << " lifecycle=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
