#include "../../tools/fixtures/HttpServer.h"
#include "Transfer.h"
#include "../esent/ChildProcess.h"
#include "../esent/TestDirectory.h"
#include <fstream>
#include <memory>
#include <iostream>
#include <iterator>
#include <chrono>

int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (argc == 4)
        {
            transfer::Request request;
            request.url = argv[2];
            request.noProxy = true;
            const auto engine = std::wstring_view(argv[1]) == L"bits" ? transfer::Engine::Bits : transfer::Engine::WinHttp;
            std::ofstream file(std::filesystem::path(argv[3]), std::ios::binary);
            Require(file.good(), "Output file");
            transfer::Fetch(engine, request, [&](std::span<const char> bytes) {
                file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                Require(file.good(), "Write output");
            });
            return 0;
        }
        Require(argc == 1, "Process experiment arguments");
        TestDirectory directory(L"transfer-processes");
        for (const std::wstring engine : {L"bits", L"winhttp"})
        {
            HttpServer server(4 * 1024 * 1024, 10);
            const auto start = std::chrono::steady_clock::now();
            std::vector<std::unique_ptr<ChildProcess>> children;
            std::vector<std::filesystem::path> paths;
            for (int i = 0; i < 3; ++i)
            {
                paths.push_back(directory.path / (engine + std::to_wstring(i) + L".bin"));
                children.push_back(std::make_unique<ChildProcess>(argv[0], engine + L" \"" + server.Url() +
                    L"?resource=" + std::to_wstring(i) + L"\" \"" + paths.back().wstring() + L"\""));
            }
            for (auto& child : children) child->Wait();
            for (const auto& path : paths)
            {
                std::ifstream file(path, std::ios::binary);
                const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
                Require(bytes == server.Payload(), "Cross-process response differs");
            }
            std::wcout << L"engine=" << engine << L" processes=3 peak_gets=" << server.peakGets.load()
                << L" elapsed_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << L'\n';
        }
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
