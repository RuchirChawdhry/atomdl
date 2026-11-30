#pragma once
#include "Schema.h"
#include "../transfer/Engine.h"
#include <optional>
#include <string>

namespace storage
{
struct DownloadRecord
{
    std::int32_t id = 0;
    std::wstring url;
    std::wstring filename;
    std::wstring destinationPath;
    DownloadStatus status = DownloadStatus::Queued;
    std::optional<std::int64_t> totalBytes;
    std::int64_t downloadedBytes = 0;
    std::int64_t dateAdded = 0;
    std::optional<std::int64_t> dateStarted;
    std::optional<std::int64_t> dateCompleted;
    std::int64_t dateModified = 0;
    std::optional<std::int32_t> errorCode;

    std::optional<GUID> bitsJobId;
    std::optional<std::int32_t> bitsState;
    std::optional<std::uint8_t> bitsPriority;
    std::optional<std::int32_t> bitsErrorContext;
    std::optional<std::int32_t> bitsErrorCount;

    transfer::Engine engine = transfer::Engine::Bits;

    std::wstring winHttpValidator;
    std::uint8_t winHttpSegments = 1;
    std::int64_t winHttpBytesPerSecond = 0;

    bool operator==(const DownloadRecord&) const = default;
};
}
