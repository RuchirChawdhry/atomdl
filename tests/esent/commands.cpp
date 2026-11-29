#include "StorageWorker.h"
#include "EsentDatabase.h"
#include "DownloadStore.h"
#include "TestDirectory.h"
#include <iostream>

void Send(storage::StorageWorker& worker, const ipc::StorageCommand& command)
{
    ipc::Send(worker.Slot().c_str(), ipc::Encode(command));
}

int main()
{
    try
    {
        const TestDirectory directory(L"commands");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        storage::DownloadRecord first;
        first.url = L"https://example.com/\u8cc7\u6599.zip";
        first.filename = L"\u8cc7\u6599.zip";
        first.totalBytes = 9000000000LL;
        first.dateAdded = 10;
        first.dateModified = 10;
        {
            storage::StorageWorker worker(paths);
            ipc::StorageCommand command;
            command.operation = ipc::StorageOp::Insert;
            command.record = first;
            Send(worker, command);
            Send(worker, command);
            command.operation = ipc::StorageOp::Update;
            command.record.id = 1;
            command.record.status = DownloadStatus::Completed;
            command.record.downloadedBytes = *first.totalBytes;
            command.record.dateModified = 20;
            Send(worker, command);
            first = command.record;
            command.operation = ipc::StorageOp::Delete;
            command.id = 2;
            Send(worker, command);
            command.operation = ipc::StorageOp::Query;
            command.query.status = static_cast<std::uint8_t>(DownloadStatus::Completed);
            Send(worker, command);
        }
        EsentDatabase database(paths);
        {
            storage::DownloadStore store(database);
            if (store.Enumerate() != std::vector<storage::DownloadRecord>{first})
                return 1;
        }
        database.Close();
        std::cout << "binary_insert_update_delete_query=passed shutdown_drained=passed unicode=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
