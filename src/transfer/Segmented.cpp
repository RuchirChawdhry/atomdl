#include "Transfer.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <future>
#include <mutex>
#include <stdexcept>

namespace transfer
{
Response SegmentedDownload(const Request& request, const std::filesystem::path& destination,
    const SegmentOptions& options, const SegmentProgress& progress)
{
    if (options.count < 2 || options.count > 64 || request.range || request.method != L"GET")
        throw std::invalid_argument("Segmented GET requires 2-64 segments and no input range");
    Request probe = request;
    probe.method = L"HEAD";
    probe.bytesPerSecond = 0;
    const Response metadata = Fetch(Engine::WinHttp, probe);
    const auto validator = Header(metadata, L"ETag");
    if (metadata.status != 200 || !metadata.contentLength || !*metadata.contentLength ||
        !validator || validator->empty() || validator->front() != L'"' ||
        Header(metadata, L"Accept-Ranges") != L"bytes")
        throw std::runtime_error("Segmented retrieval requires a known length, strong ETag and byte ranges");
    if (std::filesystem::exists(destination)) throw std::runtime_error("Segmented destination exists");
    const std::uint64_t total = *metadata.contentLength;
    const unsigned count = static_cast<unsigned>((std::min)(total, static_cast<std::uint64_t>(options.count)));
    std::ofstream initial(destination, std::ios::binary | std::ios::trunc);
    if (!initial) throw std::runtime_error("Create segmented file");
    initial.close();
    try
    {
        std::filesystem::resize_file(destination, total);
        std::fstream output(destination, std::ios::binary | std::ios::in | std::ios::out);
        if (!output) throw std::runtime_error("Open segmented file");
        std::mutex write;
        std::uint64_t transferred = 0;
        std::stop_source stop;
        const std::stop_callback cancel(request.stop, [&] { stop.request_stop(); });
        std::vector<std::future<void>> tasks;
        for (unsigned i = 0; i < count; ++i)
        {
            const std::uint64_t offset = (total / count) * i + (std::min)(static_cast<std::uint64_t>(i), total % count);
            const std::uint64_t size = total / count + (i < total % count ? 1 : 0);
            tasks.push_back(std::async(std::launch::async, [&, offset, size] {
                try
                {
                    Request part = request;
                    part.range = Range{offset, size};
                    part.allowFullResponse = false;
                    if (!part.headers.empty() && !part.headers.ends_with(L"\r\n")) part.headers += L"\r\n";
                    part.headers += L"If-Range: " + *validator + L"\r\n";
                    part.stop = stop.get_token();
                    part.bytesPerSecond = options.bytesPerSecond ? (std::max)(std::uint64_t{1}, options.bytesPerSecond / count) : 0;
                    std::uint64_t position = offset;
                    Fetch(Engine::WinHttp, part, [&](std::span<const char> data) {
                        std::lock_guard lock(write);
                        output.seekp(static_cast<std::streamoff>(position));
                        output.write(data.data(), static_cast<std::streamsize>(data.size()));
                        if (!output) throw std::runtime_error("Write segment");
                        position += data.size();
                        transferred += data.size();
                        if (progress) progress(transferred, total);
                    }, [&](const Response& response) {
                        const std::wstring range = L"bytes " + std::to_wstring(offset) + L"-" +
                            std::to_wstring(offset + size - 1) + L"/" + std::to_wstring(total);
                        if (Header(response, L"ETag") != validator || Header(response, L"Content-Range") != range)
                            throw std::runtime_error("Segment representation changed");
                    });
                    if (position != offset + size) throw std::runtime_error("Incomplete segment");
                }
                catch (...) { stop.request_stop(); throw; }
            }));
        }
        std::exception_ptr failure;
        for (auto& task : tasks)
            try { task.get(); } catch (...) { if (!failure) failure = std::current_exception(); }
        if (failure) std::rethrow_exception(failure);
        output.close();
        if (!output || transferred != total) throw std::runtime_error("Incomplete segmented file");
        Response result = metadata;
        result.bytes = transferred;
        result.incremental = true;
        return result;
    }
    catch (...)
    {
        std::error_code error;
        std::filesystem::remove(destination, error);
        throw;
    }
}
}
