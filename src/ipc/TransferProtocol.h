#pragma once
#include "StorageProtocol.h"

namespace ipc
{
enum class TransferOp : std::uint32_t { Start = 1, Pause, Cancel };
struct TransferCommand
{
    TransferOp operation = TransferOp::Start;
    storage::DownloadRecord record;
};
Datagram Encode(const TransferCommand& command);
TransferCommand DecodeTransferCommand(std::span<const std::byte> bytes);
std::wstring WinHttpSlot();
std::wstring WinHttpEventsSlot();
}
