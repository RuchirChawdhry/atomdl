#pragma once
#include "StorageProtocol.h"
#include <bits.h>

namespace ipc
{
enum class BitsOp : std::uint32_t { Create = 1, Resume, Suspend, Cancel, Retry, Priority, Inspect, Notify, Shutdown, Finalize, Reconnect };
struct BitsCommand
{
    BitsOp operation = BitsOp::Inspect;
    GUID job{};
    std::int32_t id = 0;
    BG_JOB_PRIORITY priority = BG_JOB_PRIORITY_FOREGROUND;
    storage::DownloadRecord record;
};

enum class BitsEventType : std::uint32_t { Associated = 1, State, Error, Missing, Reconnected, Properties };
struct BitsEvent
{
    BitsEventType type = BitsEventType::State;
    GUID job{};
    std::int32_t id = 0;
    BG_JOB_STATE state = BG_JOB_STATE_SUSPENDED;
    BG_JOB_PRIORITY priority = BG_JOB_PRIORITY_FOREGROUND;
    std::uint64_t total = BG_SIZE_UNKNOWN;
    std::uint64_t transferred = 0;
    HRESULT error = S_OK;
    BG_ERROR_CONTEXT context{};
    ULONG errorCount = 0;
    std::wstring details;
};
Datagram Encode(const BitsCommand& command);
BitsCommand DecodeBitsCommand(std::span<const std::byte> bytes);
Datagram Encode(const BitsEvent& event);
BitsEvent DecodeBitsEvent(std::span<const std::byte> bytes);
std::wstring BitsSlot();
std::wstring BitsEventsSlot();
}
