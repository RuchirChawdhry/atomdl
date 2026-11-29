#pragma once
#include "DatagramMailbox.h"
#include "../storage/DownloadRecord.h"
#include <string>

namespace ipc
{
enum class StorageOp : std::uint32_t { Insert = 1, Update, Delete, Query, Shutdown };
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
};

Datagram Encode(const StorageCommand& command);
StorageCommand DecodeCommand(std::span<const std::byte> bytes);
std::wstring StorageSlot();
}
