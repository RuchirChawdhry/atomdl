#pragma once
#include "Engine.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <string>
#include <vector>
#include <filesystem>

namespace transfer
{
struct Range { std::uint64_t offset; std::uint64_t length; };
enum class BitsCompletion { Callback, PollingBaseline };
enum class BitsDelivery { Finalized, Temporary };
struct Request
{
    std::wstring url;
    std::wstring method = L"GET";
    std::wstring headers;
    std::vector<char> body;
    std::optional<Range> range;
    std::optional<unsigned> enabledProtocols;
    bool requireProtocol = false;
    bool allowFullResponse = false;
    bool asynchronous = true;
    bool reuseSession = true;
    std::stop_token stop;
    std::uint64_t bytesPerSecond = 0;
    BitsCompletion bitsCompletion = BitsCompletion::Callback;
    BitsDelivery bitsDelivery = BitsDelivery::Finalized;
    bool bitsUploadReply = false;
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
    std::optional<std::uint64_t> contentLength;
    std::optional<unsigned> protocolFlags;
    unsigned bitsNotifications = 0;
    unsigned bitsStateQueries = 0;
};
using HeaderSink = std::function<void(const Response&)>;
std::optional<std::wstring> Header(const Response& response, std::wstring_view name);
using Sink = std::function<void(std::span<const char>)>;
struct Capabilities
{
    bool incremental;
    bool persistent;
    bool arbitraryRequestBody;
    bool ranges;
};
struct SegmentOptions
{
    unsigned count = 4;
    std::uint64_t bytesPerSecond = 0;
};
using SegmentProgress = std::function<void(std::uint64_t, std::uint64_t)>;
Response SegmentedDownload(const Request& request, const std::filesystem::path& destination,
    const SegmentOptions& options = {}, const SegmentProgress& progress = {});
Capabilities Describe(Engine engine);
Response Fetch(Engine engine, const Request& request, const Sink& sink = {}, const HeaderSink& headers = {});
Response FetchBits(const Request& request, const Sink& sink, const HeaderSink& headers);
Response FetchWinHttp(const Request& request, const Sink& sink, const HeaderSink& headers);
}
