#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <filesystem>

namespace transfer
{
enum class Engine { Bits, WinHttp };
struct Range { std::uint64_t offset; std::uint64_t length; };
struct Request
{
    std::wstring url;
    std::wstring method = L"GET";
    std::wstring headers;
    std::vector<char> body;
    std::optional<Range> range;
    bool dynamic = false;
    bool noProxy = false;
    unsigned timeoutMs = 30000;
};
struct Response
{
    std::optional<unsigned> status;
    std::wstring headers;
    std::vector<char> body;
    std::uint64_t bytes = 0;
    bool incremental = false;
};
using Sink = std::function<void(std::span<const char>)>;
struct Capabilities
{
    bool incremental;
    bool persistent;
    bool arbitraryRequestBody;
    bool ranges;
};
Capabilities Describe(Engine engine);
Response Fetch(Engine engine, const Request& request, const Sink& sink = {});
Response FetchBits(const Request& request, const Sink& sink);
Response FetchWinHttp(const Request& request, const Sink& sink);
}
