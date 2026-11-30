#include "TransferProtocol.h"
#include <cstring>
#include <stdexcept>

namespace ipc
{
Datagram Encode(const TransferCommand& command)
{
    StorageCommand payload;
    payload.operation = StorageOp::Update;
    payload.record = command.record;
    Datagram bytes(sizeof(command.operation));
    std::memcpy(bytes.data(), &command.operation, sizeof(command.operation));
    const Datagram record = Encode(payload);
    bytes.insert(bytes.end(), record.begin(), record.end());
    return bytes;
}
TransferCommand DecodeTransferCommand(std::span<const std::byte> bytes)
{
    TransferCommand command;
    if (bytes.size() < sizeof(command.operation)) throw std::runtime_error("Truncated transfer command");
    std::memcpy(&command.operation, bytes.data(), sizeof(command.operation));
    command.record = DecodeCommand(bytes.subspan(sizeof(command.operation))).record;
    return command;
}
std::wstring WinHttpSlot() { return LR"(\\.\mailslot\AtomDL\WinHTTP-)" + std::to_wstring(GetCurrentProcessId()); }
std::wstring WinHttpEventsSlot() { return LR"(\\.\mailslot\AtomDL\WinHTTPEvents-)" + std::to_wstring(GetCurrentProcessId()); }
}
