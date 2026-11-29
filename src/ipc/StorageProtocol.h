#pragma once
#include "DatagramMailbox.h"
#include "../storage/DownloadRecord.h"
#include <string>

namespace ipc
{
enum class StorageOp : std::uint32_t { Insert = 1, Update, Delete, Query, Shutdown, StartBits, ResumeBits, SuspendBits, CancelBits, RetryBits, PriorityBits, ReconcileBits, InspectBits };
enum class CatalogOrder : std::uint8_t { Primary, DateAdded, TotalBytes, DownloadedBytes };

struct CatalogQuery
{
    std::uint8_t status = 0;
    CatalogOrder order = CatalogOrder::Primary;
    bool descending = false;
    bool operator==(const CatalogQuery&) const = default;
};

struct StorageCommand
{
    StorageOp operation = StorageOp::Query;
    storage::DownloadRecord record;
    std::int32_t id = 0;
    CatalogQuery query;
    std::uint8_t priority = 0;
};

Datagram Encode(const StorageCommand& command);
StorageCommand DecodeCommand(std::span<const std::byte> bytes);
enum class CatalogEventType : std::uint32_t { Begin = 1, Record, End, Error, Changed, Properties };

struct CatalogEvent
{
    CatalogEventType type = CatalogEventType::Begin;
    CatalogQuery query;
    storage::DownloadRecord record;
    std::uint32_t total = 0;
    std::uint32_t active = 0;
    std::wstring error;
};

Datagram Encode(const CatalogEvent& event);
CatalogEvent DecodeEvent(std::span<const std::byte> bytes);
std::wstring StorageSlot();
std::wstring CatalogSlot();
}
