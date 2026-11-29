#include "BitsProtocol.h"
#include <cstring>
#include <stdexcept>

namespace ipc
{
namespace
{
template<class T> void Put(Datagram& bytes, const T& value)
{
    static_assert(std::is_trivially_copyable_v<T>);
    const std::span<const std::byte> data = std::as_bytes(std::span(&value, 1));
    bytes.insert(bytes.end(), data.begin(), data.end());
}
template<class T> T Take(std::span<const std::byte>& bytes)
{
    if (bytes.size() < sizeof(T)) throw std::runtime_error("Truncated BITS datagram");
    T value{};
    std::memcpy(&value, bytes.data(), sizeof(T));
    bytes = bytes.subspan(sizeof(T));
    return value;
}
}
Datagram Encode(const BitsCommand& command)
{
    Datagram bytes;
    Put(bytes, command.operation);
    Put(bytes, command.job);
    Put(bytes, command.id);
    Put(bytes, command.priority);
    if (command.operation == BitsOp::Create || command.operation == BitsOp::Reconnect)
    {
        StorageCommand storage;
        storage.operation = StorageOp::Insert;
        storage.record = command.record;
        const Datagram record = Encode(storage);
        bytes.insert(bytes.end(), record.begin(), record.end());
    }
    return bytes;
}
BitsCommand DecodeBitsCommand(std::span<const std::byte> bytes)
{
    BitsCommand command;
    command.operation = Take<BitsOp>(bytes);
    command.job = Take<GUID>(bytes);
    command.id = Take<std::int32_t>(bytes);
    command.priority = Take<BG_JOB_PRIORITY>(bytes);
    if (command.operation == BitsOp::Create || command.operation == BitsOp::Reconnect)
        command.record = DecodeCommand(bytes).record;
    else if (!bytes.empty()) throw std::runtime_error("Trailing BITS command");
    return command;
}
Datagram Encode(const BitsEvent& event)
{
    Datagram bytes;
    Put(bytes, event.type);
    Put(bytes, event.job);
    Put(bytes, event.id);
    Put(bytes, event.state);
    Put(bytes, event.priority);
    Put(bytes, event.total);
    Put(bytes, event.transferred);
    Put(bytes, event.error);
    Put(bytes, event.context);
    Put(bytes, event.errorCount);
    if (event.type == BitsEventType::Properties)
    {
        Put(bytes, static_cast<std::uint32_t>(event.details.size()));
        const std::byte* start = reinterpret_cast<const std::byte*>(event.details.data());
        bytes.insert(bytes.end(), start, start + event.details.size() * sizeof(wchar_t));
    }
    return bytes;
}
BitsEvent DecodeBitsEvent(std::span<const std::byte> bytes)
{
    BitsEvent event;
    event.type = Take<BitsEventType>(bytes);
    event.job = Take<GUID>(bytes);
    event.id = Take<std::int32_t>(bytes);
    event.state = Take<BG_JOB_STATE>(bytes);
    event.priority = Take<BG_JOB_PRIORITY>(bytes);
    event.total = Take<std::uint64_t>(bytes);
    event.transferred = Take<std::uint64_t>(bytes);
    event.error = Take<HRESULT>(bytes);
    event.context = Take<BG_ERROR_CONTEXT>(bytes);
    event.errorCount = Take<ULONG>(bytes);
    if (event.type == BitsEventType::Properties)
    {
        const std::uint32_t length = Take<std::uint32_t>(bytes);
        if (length > bytes.size() / sizeof(wchar_t)) throw std::runtime_error("Truncated BITS details");
        event.details.resize(length);
        std::memcpy(event.details.data(), bytes.data(), length * sizeof(wchar_t));
        bytes = bytes.subspan(length * sizeof(wchar_t));
    }
    if (!bytes.empty()) throw std::runtime_error("Trailing BITS event");
    return event;
}
std::wstring BitsSlot() { return LR"(\\.\mailslot\AtomDL\BITS-)" + std::to_wstring(GetCurrentProcessId()); }
std::wstring BitsEventsSlot() { return LR"(\\.\mailslot\AtomDL\BITSEvents-)" + std::to_wstring(GetCurrentProcessId()); }
}
