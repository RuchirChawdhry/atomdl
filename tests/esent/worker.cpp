#include "StorageWorker.h"
#include "EsentDatabase.h"
#include "DownloadStore.h"
#include "TestDirectory.h"
#include <iostream>

int main()
{
    try
    {
        const TestDirectory directory(L"worker");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        {
            storage::StorageWorker worker(paths);
        }
        EsentDatabase database(paths);
        if (database.Created())
            return 1;
        {
            storage::DownloadStore store(database);
            if (!store.Enumerate().empty())
                return 1;
        }
        database.Close();
        std::cout << "worker_lifecycle=passed reopen=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
