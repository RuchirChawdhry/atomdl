#include "HttpServer.h"
#include "BitsManager.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <fstream>
#include <iostream>
#include <chrono>

int main()
{
    try
    {
        HttpServer server;
        const TestDirectory directory(L"bits");
        const std::filesystem::path destination = directory.path / L"payload.bin";
        bits::Manager manager;
        GUID id{};
        Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
        bits::Check(manager.Native()->CreateJob(L"AtomDL B002", BG_JOB_TYPE_DOWNLOAD,
            &id, job.GetAddressOf()), "CreateJob");
        try
        {
            bits::Check(job->AddFile(server.Url().c_str(), destination.c_str()), "AddFile");
            bits::Check(job->SetPriority(BG_JOB_PRIORITY_FOREGROUND), "SetPriority");
            bits::Check(job->SetProxySettings(BG_JOB_PROXY_USAGE_NO_PROXY, nullptr, nullptr), "No proxy");
            const auto start = std::chrono::steady_clock::now();
            bits::Check(job->Resume(), "Resume");
            BG_JOB_STATE state = BG_JOB_STATE_QUEUED;
            for (int i = 0; i < 600; ++i)
            {
                bits::Check(job->GetState(&state), "GetState");
                if (state == BG_JOB_STATE_TRANSFERRED || state == BG_JOB_STATE_ERROR)
                    break;
                Sleep(100);
            }
            if (state != BG_JOB_STATE_TRANSFERRED)
            {
                Microsoft::WRL::ComPtr<IBackgroundCopyError> error;
                if (SUCCEEDED(job->GetError(error.GetAddressOf())))
                {
                    BG_ERROR_CONTEXT context{};
                    HRESULT code = S_OK;
                    error->GetError(&context, &code);
                    std::cerr << "bits_error_context=" << context << " hresult=" << code << '\n';
                }
                throw std::runtime_error("BITS did not transfer: state " + std::to_string(state));
            }
            Require(!std::filesystem::exists(destination), "File not finalized yet");
            bits::Check(job->Complete(), "Complete");
            const double ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            std::ifstream file(destination, std::ios::binary);
            const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
            Require(bytes == server.Payload(), "Exact payload");
            std::cout << "bits_transfer=passed bytes=" << bytes.size() << " elapsed_ms=" << ms
                << " head=" << server.heads.load() << " get=" << server.gets.load() << " range=" << server.ranges.load() << '\n';
        }
        catch (...)
        {
            job->Cancel();
            throw;
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
