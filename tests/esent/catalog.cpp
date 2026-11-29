#include "StorageWorker.h"
#include "TestDirectory.h"
#include <iostream>
#include <stdexcept>

ipc::CatalogEvent Next(ipc::DatagramMailbox& mailbox)
{
    if (WaitForSingleObject(mailbox.Event(), 5000) != WAIT_OBJECT_0)
        throw std::runtime_error("Catalog event timeout");
    const ipc::CatalogEvent event = ipc::DecodeEvent(mailbox.Take());
    mailbox.Arm();
    return event;
}

int main()
{
    try
    {
        const TestDirectory directory(L"catalog");
        ipc::DatagramMailbox mailbox;
        mailbox.Open(ipc::CatalogSlot().c_str());
        storage::StorageWorker worker(DatabasePaths::Create(directory.path), ipc::CatalogSlot());
        ipc::StorageCommand command;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        const ipc::CatalogEvent empty = Next(mailbox);
        if (empty.type != ipc::CatalogEventType::Begin || empty.total != 0 ||
            Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.operation = ipc::StorageOp::Insert;
        command.record.url = L"https://example.com/\u8cc7\u6599.zip";
        command.record.filename = L"\u8cc7\u6599.zip";
        command.record.totalBytes = 9000000000LL;
        command.record.dateAdded = 1;
        command.record.dateModified = 1;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        const ipc::CatalogEvent begin = Next(mailbox);
        const ipc::CatalogEvent row = Next(mailbox);
        command.record.id = 1;
        if (begin.type != ipc::CatalogEventType::Begin || begin.total != 1 ||
            row.type != ipc::CatalogEventType::Record || row.record != command.record ||
            Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.operation = ipc::StorageOp::Query;
        command.query.status = static_cast<std::uint8_t>(DownloadStatus::Completed);
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        const ipc::CatalogEvent filtered = Next(mailbox);
        if (filtered.type != ipc::CatalogEventType::Begin || filtered.query != command.query ||
            filtered.total != 1 || Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.query.status = static_cast<std::uint8_t>(DownloadStatus::Queued);
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        if (Next(mailbox).query != command.query || Next(mailbox).record.id != 1 ||
            Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.operation = ipc::StorageOp::Delete;
        command.id = 1;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        const ipc::CatalogEvent removed = Next(mailbox);
        if (removed.type != ipc::CatalogEventType::Begin || removed.total != 0 ||
            Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.operation = ipc::StorageOp::Insert;
        command.record.id = 0;
        command.record.totalBytes = 100;
        command.record.dateAdded = 30;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        if (Next(mailbox).total != 1 || Next(mailbox).record.totalBytes != 100 ||
            Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.record.totalBytes = 9000000000LL;
        command.record.dateAdded = 10;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        if (Next(mailbox).total != 2 || Next(mailbox).type != ipc::CatalogEventType::Record ||
            Next(mailbox).type != ipc::CatalogEventType::Record || Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.operation = ipc::StorageOp::Query;
        command.query.order = ipc::CatalogOrder::TotalBytes;
        command.query.descending = true;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        if (Next(mailbox).query != command.query || Next(mailbox).record.totalBytes != 9000000000LL ||
            Next(mailbox).record.totalBytes != 100 || Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        command.query.order = ipc::CatalogOrder::DateAdded;
        command.query.descending = false;
        ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
        if (Next(mailbox).query != command.query || Next(mailbox).record.dateAdded != 10 ||
            Next(mailbox).record.dateAdded != 30 || Next(mailbox).type != ipc::CatalogEventType::End)
            return 1;
        std::cout << "catalog_empty_insert_delete=passed unicode=passed indexed_category=passed indexed_sort=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
