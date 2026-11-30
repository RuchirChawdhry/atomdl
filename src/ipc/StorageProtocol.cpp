#include "StorageProtocol.h"
#include <cstring>
#include <stdexcept>
#include <type_traits>

namespace ipc
{
namespace
{
class Writer
{
public:
    Datagram bytes;

    template<class T> void Put(T value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        const std::byte* first = reinterpret_cast<const std::byte*>(&value);
        bytes.insert(bytes.end(), first, first + sizeof(T));
    }

    void Text(const std::wstring& text)
    {
        if (text.size() > MaxDatagram / sizeof(wchar_t))
            throw std::runtime_error("Text exceeds mailslot capacity");
        Put(static_cast<std::uint32_t>(text.size()));
        const std::byte* first = reinterpret_cast<const std::byte*>(text.data());
        bytes.insert(bytes.end(), first, first + text.size() * sizeof(wchar_t));
    }

    template<class T> void Optional(const std::optional<T>& value)
    {
        Put(static_cast<std::uint8_t>(value.has_value()));
        if (value)
            Put(*value);
    }

    void Record(const storage::DownloadRecord& record)
    {
        Put(record.id);
        Text(record.url);
        Text(record.filename);
        Text(record.destinationPath);
        Put(static_cast<std::uint8_t>(record.status));
        Optional(record.totalBytes);
        Put(record.downloadedBytes);
        Put(record.dateAdded);
        Optional(record.dateStarted);
        Optional(record.dateCompleted);
        Put(record.dateModified);
        Optional(record.errorCode);
        Optional(record.bitsJobId);
        Optional(record.bitsState);
        Optional(record.bitsPriority);
        Optional(record.bitsErrorContext);
        Optional(record.bitsErrorCount);
        Put(static_cast<std::uint8_t>(record.engine));
        Text(record.winHttpValidator);
        Put(record.winHttpSegments);
        Put(record.winHttpBytesPerSecond);
    }

    void Query(const CatalogQuery& query)
    {
        Put(query.status);
        Put(static_cast<std::uint8_t>(query.order));
        Put(static_cast<std::uint8_t>(query.descending));
    }
};

class Reader
{
public:
    explicit Reader(std::span<const std::byte> input) : bytes(input) {}

    template<class T> T Get()
    {
        if (bytes.size() < sizeof(T))
            throw std::runtime_error("Truncated storage datagram");
        T value{};
        std::memcpy(&value, bytes.data(), sizeof(T));
        bytes = bytes.subspan(sizeof(T));
        return value;
    }

    std::wstring Text()
    {
        const std::uint32_t count = Get<std::uint32_t>();
        if (count > bytes.size() / sizeof(wchar_t))
            throw std::runtime_error("Truncated Unicode text");
        std::wstring text(count, L'\0');
        const std::size_t length = count * sizeof(wchar_t);
        if (length)
            std::memcpy(text.data(), bytes.data(), length);
        bytes = bytes.subspan(length);
        return text;
    }

    template<class T> std::optional<T> Optional()
    {
        if (Get<std::uint8_t>())
            return Get<T>();
        return std::nullopt;
    }

    storage::DownloadRecord Record()
    {
        storage::DownloadRecord record;
        record.id = Get<std::int32_t>();
        record.url = Text();
        record.filename = Text();
        record.destinationPath = Text();
        record.status = static_cast<DownloadStatus>(Get<std::uint8_t>());
        record.totalBytes = Optional<std::int64_t>();
        record.downloadedBytes = Get<std::int64_t>();
        record.dateAdded = Get<std::int64_t>();
        record.dateStarted = Optional<std::int64_t>();
        record.dateCompleted = Optional<std::int64_t>();
        record.dateModified = Get<std::int64_t>();
        record.errorCode = Optional<std::int32_t>();
        record.bitsJobId = Optional<GUID>();
        record.bitsState = Optional<std::int32_t>();
        record.bitsPriority = Optional<std::uint8_t>();
        record.bitsErrorContext = Optional<std::int32_t>();
        record.bitsErrorCount = Optional<std::int32_t>();
        record.engine = static_cast<transfer::Engine>(Get<std::uint8_t>());
        record.winHttpValidator = Text();
        record.winHttpSegments = Get<std::uint8_t>();
        record.winHttpBytesPerSecond = Get<std::int64_t>();
        return record;
    }

    CatalogQuery Query()
    {
        CatalogQuery query;
        query.status = Get<std::uint8_t>();
        query.order = static_cast<CatalogOrder>(Get<std::uint8_t>());
        query.descending = Get<std::uint8_t>() != 0;
        return query;
    }

    void Finish()
    {
        if (!bytes.empty())
            throw std::runtime_error("Trailing storage datagram bytes");
    }

private:
    std::span<const std::byte> bytes;
};
}

Datagram Encode(const StorageCommand& command)
{
    Writer writer;
    writer.Put(static_cast<std::uint32_t>(command.operation));
    switch (command.operation)
    {
    case StorageOp::Insert:
    case StorageOp::Update:
    case StorageOp::StartBits: writer.Record(command.record); break;
    case StorageOp::Delete:
    case StorageOp::ResumeBits:
    case StorageOp::SuspendBits:
    case StorageOp::CancelBits:
    case StorageOp::InspectBits:
    case StorageOp::RetryBits: writer.Put(command.id); break;
    case StorageOp::PriorityBits: writer.Put(command.id); writer.Put(command.priority); break;
    case StorageOp::ReconcileBits: break;
    case StorageOp::Query: writer.Query(command.query); break;
    case StorageOp::Shutdown: break;
    }
    return std::move(writer.bytes);
}

StorageCommand DecodeCommand(std::span<const std::byte> bytes)
{
    Reader reader(bytes);
    StorageCommand command;
    command.operation = static_cast<StorageOp>(reader.Get<std::uint32_t>());
    switch (command.operation)
    {
    case StorageOp::Insert:
    case StorageOp::Update:
    case StorageOp::StartBits: command.record = reader.Record(); break;
    case StorageOp::Delete:
    case StorageOp::ResumeBits:
    case StorageOp::SuspendBits:
    case StorageOp::CancelBits:
    case StorageOp::InspectBits:
    case StorageOp::RetryBits: command.id = reader.Get<std::int32_t>(); break;
    case StorageOp::PriorityBits: command.id = reader.Get<std::int32_t>(); command.priority = reader.Get<std::uint8_t>(); break;
    case StorageOp::ReconcileBits: break;
    case StorageOp::Query: command.query = reader.Query(); break;
    case StorageOp::Shutdown: break;
    default: throw std::runtime_error("Unknown storage command");
    }
    reader.Finish();
    return command;
}

std::wstring StorageSlot()
{
    return LR"(\\.\mailslot\AtomDL\Storage-)" + std::to_wstring(GetCurrentProcessId());
}

Datagram Encode(const CatalogEvent& event)
{
    Writer writer;
    writer.Put(static_cast<std::uint32_t>(event.type));
    writer.Query(event.query);
    switch (event.type)
    {
    case CatalogEventType::Begin: writer.Put(event.total); writer.Put(event.active); break;
    case CatalogEventType::Changed:
    case CatalogEventType::Record: writer.Record(event.record); break;
    case CatalogEventType::End: break;
    case CatalogEventType::Properties:
    case CatalogEventType::Error: writer.Text(event.error); break;
    }
    return std::move(writer.bytes);
}

CatalogEvent DecodeEvent(std::span<const std::byte> bytes)
{
    Reader reader(bytes);
    CatalogEvent event;
    event.type = static_cast<CatalogEventType>(reader.Get<std::uint32_t>());
    event.query = reader.Query();
    switch (event.type)
    {
    case CatalogEventType::Begin: event.total = reader.Get<std::uint32_t>(); event.active = reader.Get<std::uint32_t>(); break;
    case CatalogEventType::Changed:
    case CatalogEventType::Record: event.record = reader.Record(); break;
    case CatalogEventType::End: break;
    case CatalogEventType::Properties:
    case CatalogEventType::Error: event.error = reader.Text(); break;
    default: throw std::runtime_error("Unknown catalog event");
    }
    reader.Finish();
    return event;
}

std::wstring CatalogSlot()
{
    return LR"(\\.\mailslot\AtomDL\Catalog-)" + std::to_wstring(GetCurrentProcessId());
}
}
