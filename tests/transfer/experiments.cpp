#include "../../tools/fixtures/HttpServer.h"
#include "Transfer.h"
#include <psapi.h>
#include <chrono>
#include <future>
#include <iostream>
#include <string_view>
#include <numeric>

using transfer::Engine;
using Clock = std::chrono::steady_clock;

std::vector<char> Bytes(const std::string& value) { return {value.begin(), value.end()}; }
void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
const char* Name(Engine engine) { return engine == Engine::Bits ? "bits" : "winhttp"; }
transfer::Request MakeRequest(HttpServer& server, const wchar_t* path = L"/payload.bin")
{
    transfer::Request request;
    request.url = server.Url(path);
    request.noProxy = true;
    request.timeoutMs = 15000;
    return request;
}
std::uint64_t Cpu()
{
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        throw std::runtime_error("GetProcessTimes");
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime;
    return k.QuadPart + u.QuadPart;
}
void Run(Engine engine, const std::string& experiment, const transfer::Request& request,
    const std::vector<char>& expected, unsigned count = 1, unsigned concurrency = 1)
{
    const auto start = Clock::now();
    const std::uint64_t cpu = Cpu();
    std::vector<double> times(count);
    std::vector<std::future<void>> workers;
    std::atomic<unsigned> next{0};
    std::atomic<std::uint64_t> total{0};
    for (unsigned worker = 0; worker < concurrency; ++worker)
        workers.push_back(std::async(std::launch::async, [&] {
            for (;;)
            {
                const unsigned index = next.fetch_add(1);
                if (index >= count) return;
                const auto began = Clock::now();
                const transfer::Response result = transfer::Fetch(engine, request);
                Require(result.body == expected && result.bytes == expected.size(), "Response bytes differ");
                times[index] = std::chrono::duration<double, std::milli>(Clock::now() - began).count();
                total += result.bytes;
            }
        }));
    for (auto& worker : workers) worker.get();
    const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
        throw std::runtime_error("GetProcessMemoryInfo");
    std::sort(times.begin(), times.end());
    const auto percentile = [&times](unsigned p) { return times[(times.size() - 1) * p / 100]; };
    std::cout << "{\"experiment\":\"" << experiment << "\",\"engine\":\"" << Name(engine)
        << "\",\"requests\":" << count << ",\"concurrency\":" << concurrency
        << ",\"elapsed_ms\":" << elapsed << ",\"median_ms\":" << percentile(50)
        << ",\"p95_ms\":" << percentile(95) << ",\"p99_ms\":" << percentile(99)
        << ",\"bytes\":" << total.load() << ",\"client_and_fixture_cpu_ms\":" << (Cpu() - cpu) / 10000.0
        << ",\"process_peak_working_set\":" << memory.PeakWorkingSetSize << "}\n";
}
void Both(const std::string& id, const transfer::Request& request, const std::vector<char>& expected,
    unsigned count = 1, unsigned concurrency = 1)
{
    for (Engine engine : {Engine::Bits, Engine::WinHttp})
        Run(engine, id, request, expected, count, concurrency);
}
int main(int argc, char** argv)
{
    try
    {
        if (argc != 2) throw std::invalid_argument("Specify E01-E14");
        const std::string id = argv[1];
        if (id == "E01")
        {
            const std::string json = "{\"data\":\"" + std::string(1013, 'x') + "\"}";
            Require(json.size() == 1024, "JSON fixture size");
            HttpServer server(Bytes(json));
            Both(id, MakeRequest(server), server.Payload(), 3);
        }
        else if (id == "E02")
        {
            HttpServer server(Bytes("<html><body>AtomDL resource</body></html>"));
            Both(id, MakeRequest(server), server.Payload(), 100, 8);
        }
        else if (id == "E03" || id == "E09")
        {
            HttpServer server(Bytes(id == "E03" ? "{\"dynamic\":true}" :
                "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>AtomDL</title><link>http://example.org</link><description>Fixture</description></channel></rss>"));
            auto request = MakeRequest(server, L"/dynamic");
            request.dynamic = true;
            Both(id, request, server.Payload());
        }
        else if (id == "E04")
        {
            HttpServer server(1024);
            auto request = MakeRequest(server, L"/auth");
            request.headers = L"Authorization: Bearer atomdl-fixture\r\n";
            Both(id, request, server.Payload());
        }
        else if (id == "E07")
        {
            HttpServer server(1024 * 1024);
            auto request = MakeRequest(server);
            for (const std::uint64_t offset : {0ULL, 65536ULL, 983040ULL})
            {
                request.range = transfer::Range{offset, 4096};
                const auto begin = server.Payload().begin() + static_cast<std::ptrdiff_t>(offset);
                Both(id, request, std::vector<char>(begin, begin + 4096));
            }
        }
        else if (id == "E13")
        {
            HttpServer server(8 * 1024 * 1024);
            Both(id, MakeRequest(server), server.Payload(), 3);
        }
        else if (id == "E14")
        {
            HttpServer server(1024);
            for (Engine engine : {Engine::Bits, Engine::WinHttp})
            {
                std::vector<char> bytes;
                const auto result = transfer::Fetch(engine, MakeRequest(server), [&bytes](std::span<const char> chunk) {
                    bytes.insert(bytes.end(), chunk.begin(), chunk.end());
                });
                Require(result.body.empty() && bytes == server.Payload(), "Sink response differs");
                Require(result.incremental == transfer::Describe(engine).incremental, "Incorrect delivery capability");
                std::cout << "engine=" << Name(engine) << " incremental=" << result.incremental
                    << " bytes=" << result.bytes << '\n';
            }
        }
        else if (id == "E10")
        {
            HttpServer server(1024);
            auto request = MakeRequest(server, L"/echo");
            request.method = L"POST";
            request.body = Bytes("AtomDL echo");
            Run(Engine::WinHttp, id, request, request.body);
            try { transfer::Fetch(Engine::Bits, request); }
            catch (const std::invalid_argument& error)
            {
                std::cout << "BITS generic POST unsupported by adapter: " << error.what() << '\n';
                return 0;
            }
            throw std::runtime_error("Expected unsupported generic BITS request body");
        }
        else throw std::invalid_argument("Experiment not implemented");
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
