#include "../../tools/fixtures/HttpServer.h"
#include "Transfer.h"
#include <psapi.h>
#include <winsvc.h>
#include <cmath>
#include <chrono>
#include <future>
#include <iostream>
#include <string_view>
#include <numeric>
#include <syncstream>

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
std::uint64_t Cpu(HANDLE process = GetCurrentProcess())
{
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(process, &created, &exited, &kernel, &user))
        throw std::runtime_error("GetProcessTimes");
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime;
    return k.QuadPart + u.QuadPart;
}
HANDLE BitsServiceProcess()
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return nullptr;
    SC_HANDLE service = OpenServiceW(manager, L"BITS", SERVICE_QUERY_STATUS);
    SERVICE_STATUS_PROCESS status{};
    DWORD bytes = 0;
    const bool running = service && QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
        reinterpret_cast<BYTE*>(&status), sizeof(status), &bytes) && status.dwProcessId;
    if (service) CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return running ? OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, status.dwProcessId) : nullptr;
}
void Run(Engine engine, const std::string& experiment, const transfer::Request& request,
    const std::vector<char>& expected, unsigned count = 1, unsigned concurrency = 1, bool distinct = false,
    std::optional<Clock::time_point> origin = std::nullopt)
{
    const auto start = Clock::now();
    const std::uint64_t cpu = Cpu();
    HANDLE service = experiment == "E13" ? BitsServiceProcess() : nullptr;
    const std::uint64_t serviceCpu = service ? Cpu(service) : 0;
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
                transfer::Request current = request;
                if (distinct) current.url += L"?resource=" + std::to_wstring(index);
                const transfer::Response result = transfer::Fetch(engine, current);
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
    const auto percentile = [&times](unsigned p) { return times[(times.size() * p + 99) / 100 - 1]; };
    PROCESS_MEMORY_COUNTERS_EX serviceMemory{};
    serviceMemory.cb = sizeof(serviceMemory);
    const bool serviceMeasured = service && GetProcessMemoryInfo(service, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&serviceMemory), sizeof(serviceMemory));
    const std::string serviceCpuMs = serviceMeasured ? std::to_string((Cpu(service) - serviceCpu) / 10000.0) : "null";
    if (service) CloseHandle(service);
    std::osyncstream(std::cout) << "{\"experiment\":\"" << experiment << "\",\"engine\":\"" << Name(engine)
        << "\",\"requests\":" << count << ",\"concurrency\":" << concurrency
        << ",\"elapsed_ms\":" << elapsed << ",\"median_ms\":" << percentile(50)
        << ",\"p95_ms\":" << percentile(95) << ",\"p99_ms\":" << percentile(99)
        << ",\"bytes\":" << total.load() << ",\"client_and_fixture_cpu_ms\":" << (Cpu() - cpu) / 10000.0
        << ",\"process_peak_working_set\":" << memory.PeakWorkingSetSize
        << ",\"throughput_mib_s\":" << total.load() / 1048576.0 / (elapsed / 1000.0)
        << ",\"start_ms\":" << (origin ? std::chrono::duration<double, std::milli>(start - *origin).count() : 0)
        << ",\"end_ms\":" << (origin ? std::chrono::duration<double, std::milli>(start - *origin).count() + elapsed : elapsed)
        << ",\"bits_service_cpu_ms\":" << serviceCpuMs
        << ",\"bits_service_private_bytes\":" << (serviceMeasured ? std::to_string(serviceMemory.PrivateUsage) : "null") << "}\n";
}
void Both(const std::string& id, const transfer::Request& request, const std::vector<char>& expected,
    unsigned count = 1, unsigned concurrency = 1, bool distinct = false)
{
    for (Engine engine : {Engine::Bits, Engine::WinHttp})
        Run(engine, id, request, expected, count, concurrency, distinct);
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
            Both(id, MakeRequest(server), server.Payload(), 100, 8, true);
        }
        else if (id == "E03" || id == "E09")
        {
            for (Engine engine : {Engine::Bits, Engine::WinHttp})
            {
                HttpServer server(1024);
                auto request = MakeRequest(server, id == "E03" ? L"/rest" : L"/rss");
                request.dynamic = true;
                for (unsigned version = 1; version <= 3; ++version)
                {
                    server.changes = version;
                    const std::string expected = id == "E03" ? "{\"version\":" + std::to_string(version) + "}" :
                        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>AtomDL</title><link>http://example.org</link><description>Revision " +
                        std::to_string(version) + "</description></channel></rss>";
                    Run(engine, id, request, Bytes(expected));
                }
                Require(server.changes == 3, "Three changed responses");
            }
        }
        else if (id == "E04")
        {
            HttpServer server(1024);
            auto request = MakeRequest(server, L"/auth");
            request.headers = L"Authorization: Bearer atomdl-fixture\r\n";
            Both(id, request, server.Payload());
        }
        else if (id == "E05")
        {
            HttpServer css(Bytes("body{color:#000}"));
            HttpServer js(Bytes("document.title='AtomDL';"));
            HttpServer image(Bytes("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1\" height=\"1\"/>"));
            const auto ascii = [](const std::wstring& text) { return std::string(text.begin(), text.end()); };
            HttpServer page(Bytes("<html><link rel=\"stylesheet\" href=\"" + ascii(css.Url()) +
                "\"><script src=\"" + ascii(js.Url()) + "\"></script><img src=\"" + ascii(image.Url()) + "\"></html>"));
            for (Engine engine : {Engine::Bits, Engine::WinHttp})
            {
                const auto start = Clock::now();
                Run(engine, id + ".document", MakeRequest(page), page.Payload(), 1, 1, false, start);
                auto a = std::async(std::launch::async, [&] { Run(engine, id + ".css", MakeRequest(css), css.Payload(), 1, 1, false, start); });
                auto b = std::async(std::launch::async, [&] { Run(engine, id + ".js", MakeRequest(js), js.Payload(), 1, 1, false, start); });
                auto c = std::async(std::launch::async, [&] { Run(engine, id + ".image", MakeRequest(image), image.Payload(), 1, 1, false, start); });
                a.get(); b.get(); c.get();
                std::cout << "page_engine=" << Name(engine) << " elapsed_ms="
                    << std::chrono::duration<double, std::milli>(Clock::now() - start).count() << '\n';
            }
        }
        else if (id == "E06")
        {
            // 1x1, 24-bit BMP: 54 byte header and four bytes of padded pixel data.
            std::vector<char> bmp(58, 0);
            bmp[0] = 'B'; bmp[1] = 'M'; bmp[2] = 58; bmp[10] = 54;
            bmp[14] = 40; bmp[18] = 1; bmp[22] = 1; bmp[26] = 1;
            bmp[28] = 24; bmp[34] = 4; bmp[54] = 127;
            HttpServer server(bmp);
            Both(id, MakeRequest(server, L"/thumbnail.bmp"), server.Payload(), 1000, 16, true);
        }
        else if (id == "E08")
        {
            // Valid ZIP with one zero-length stored entry named a.txt.
            std::vector<char> zip;
            const auto put = [&zip](std::uint32_t value, unsigned bytes) {
                for (unsigned i = 0; i < bytes; ++i) zip.push_back(static_cast<char>((value >> (8 * i)) & 255));
            };
            const auto name = [&zip] { const std::string value = "a.txt"; zip.insert(zip.end(), value.begin(), value.end()); };
            put(0x04034b50,4); put(20,2); put(0,2); put(0,2); put(0,2); put(33,2);
            put(0,4); put(0,4); put(0,4); put(5,2); put(0,2); name();
            const std::uint64_t central = zip.size();
            put(0x02014b50,4); put(20,2); put(20,2); put(0,2); put(0,2); put(0,2); put(33,2);
            put(0,4); put(0,4); put(0,4); put(5,2); put(0,2); put(0,2); put(0,2); put(0,2); put(0,4); put(0,4); name();
            const std::uint64_t centralSize = zip.size() - central;
            put(0x06054b50,4); put(0,2); put(0,2); put(1,2); put(1,2);
            put(static_cast<std::uint32_t>(centralSize),4); put(static_cast<std::uint32_t>(central),4); put(0,2);
            HttpServer server(zip);
            for (Engine engine : {Engine::Bits, Engine::WinHttp})
            {
                auto request = MakeRequest(server, L"/archive.zip");
                request.range = transfer::Range{zip.size() - 22, 22};
                const auto tail = transfer::Fetch(engine, request).body;
                Require(tail.size() == 22 && tail[0] == 'P' && tail[1] == 'K' && tail[2] == 5 && tail[3] == 6, "ZIP end record");
                const auto read = [&tail](unsigned offset) {
                    std::uint32_t result = 0;
                    for (unsigned i = 0; i < 4; ++i) result |= static_cast<std::uint32_t>(static_cast<unsigned char>(tail[offset+i])) << (8*i);
                    return result;
                };
                request.range = transfer::Range{read(16), read(12)};
                const auto directory = transfer::Fetch(engine, request).body;
                Require(directory.size() == centralSize &&
                    std::equal(directory.begin(), directory.end(), zip.begin() + static_cast<std::ptrdiff_t>(central)), "ZIP central directory");
                std::cout << "engine=" << Name(engine) << " zip_directory_bytes=" << directory.size() << '\n';
            }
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
            request.url = server.Url(L"/bits-upload");
            request.bitsUploadReply = true;
            Run(Engine::Bits, id, request, request.body);
            Require(server.uploads == 1, "Native BITS upload completed");
        }
        else throw std::invalid_argument("Experiment not implemented");
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
