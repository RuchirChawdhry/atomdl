#include "HttpServer.h"
#include "BitsWorker.h"
#include "StorageWorker.h"
#include "DownloadStore.h"
#include "../esent/TestDirectory.h"
#include "../esent/ChildProcess.h"
#include <iostream>
#include <fstream>

int main()
{
    try
    {
        HttpServer server;
        const TestDirectory directory(L"bits-association");
        const DatabasePaths paths = DatabasePaths::Create(directory.path / L"db");
        storage::DownloadRecord record;
        record.url = server.Url();
        record.filename = L"payload.bin";
        record.destinationPath = (directory.path / L"payload.bin").wstring();
        {
            EsentDatabase database(paths);
            {
                storage::DownloadStore store(database);
                record.id = store.Insert(record);
            }
            database.Close();
        }
        ipc::DatagramMailbox catalog;
        catalog.Open(ipc::CatalogSlot().c_str());
        {
            storage::StorageWorker storage(paths, ipc::CatalogSlot(), true);
            bits::Worker worker(ipc::BitsEventsSlot(), L"association-test");
            ipc::StorageCommand command;
            command.operation = ipc::StorageOp::StartBits;
            command.record = record;
            ipc::Send(storage.Slot().c_str(), ipc::Encode(command));
            bool completed = false, associated = false;
            const ULONGLONG start = GetTickCount64();
            while (!completed && GetTickCount64() - start < 60000)
            {
                Require(WaitForSingleObject(catalog.Event(), 10000) == WAIT_OBJECT_0, "Catalog wait");
                const ipc::CatalogEvent event = ipc::DecodeEvent(catalog.Take());
                catalog.Arm();
                Require(event.type != ipc::CatalogEventType::Error, "Catalog error");
                if (event.type == ipc::CatalogEventType::Record)
                {
                    associated = associated || event.record.bitsJobId.has_value();
                    completed = event.record.status == DownloadStatus::Completed;
                }
            }
            Require(completed && associated, "Persistent association and completion");
        }
        EsentDatabase database(paths);
        {
            storage::DownloadStore store(database);
            const auto result = store.Get(record.id);
            Require(result && result->bitsJobId && result->status == DownloadStatus::Completed &&
                result->downloadedBytes == static_cast<std::int64_t>(server.Payload().size()),
                "Persisted completed record");
            Require(store.GetByBitsId(*result->bitsJobId) == result, "Indexed GUID");
        }
        database.Close();
        std::ifstream file(record.destinationPath, std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
        Require(bytes == server.Payload(), "Exact file");
        std::cout << "bits_esent_association=passed finalized=passed bytes=" << bytes.size() << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
