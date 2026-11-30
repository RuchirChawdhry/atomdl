#include "Transfer.h"
#include <stdexcept>
#include <limits>
#include <cwchar>

namespace transfer
{
Capabilities Describe(Engine engine)
{
    switch (engine)
    {
    case Engine::Bits: return {false, true, false, true};
    case Engine::WinHttp: return {true, false, true, true};
    }
    throw std::invalid_argument("Unknown transfer engine");
}
std::optional<std::wstring> Header(const Response& response, std::wstring_view name)
{
    std::wstring_view remaining(response.headers);
    while (!remaining.empty())
    {
        const std::size_t end = remaining.find(L"\r\n");
        const std::wstring_view line = remaining.substr(0, end);
        const std::size_t colon = line.find(L':');
        if (colon == name.size() && _wcsnicmp(line.data(), name.data(), name.size()) == 0)
        {
            std::wstring_view value = line.substr(colon + 1);
            while (!value.empty() && (value.front() == L' ' || value.front() == L'\t')) value.remove_prefix(1);
            while (!value.empty() && (value.back() == L' ' || value.back() == L'\t')) value.remove_suffix(1);
            return std::wstring(value);
        }
        if (end == std::wstring_view::npos) break;
        remaining.remove_prefix(end + 2);
    }
    return std::nullopt;
}
Response Fetch(Engine engine, const Request& request, const Sink& sink, const HeaderSink& headers)
{
    if (request.range && (!request.range->length ||
        request.range->offset > (std::numeric_limits<std::uint64_t>::max)() - (request.range->length - 1)))
        throw std::invalid_argument("Invalid byte range");
    switch (engine)
    {
    case Engine::Bits:
        if (request.bytesPerSecond) throw std::invalid_argument("BITS does not expose an exact per-request bandwidth cap");
        return FetchBits(request, sink, headers);
    case Engine::WinHttp: return FetchWinHttp(request, sink, headers);
    }
    throw std::invalid_argument("Unknown transfer engine");
}
}
