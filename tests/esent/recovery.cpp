#include "DownloadStore.h"
#include "StorageTransaction.h"
#include "TestDirectory.h"
#include "ChildProcess.h"
#include "PersistentSample.h"
#include <chrono>
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (argc == 3)
        {
            HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, argv[2]);
            Require(ready != nullptr, "Open recovery event");
            EsentDatabase database(DatabasePaths::Create(argv[1]));
            storage::DownloadStore store(database);
            storage::DownloadRecord committed = PersistentSample(0);
            committed.id = store.Insert(committed);
            Require(committed.id == 1, "Committed ID");
            storage::StorageTransaction transaction(database.Session());
            storage::DownloadRecord changed = committed;
            changed.status = DownloadStatus::Failed;
            changed.errorCode = 42;
            Require(store.Update(changed), "Uncommitted update");
            Require(store.Insert(PersistentSample(1)) > 1, "Uncommitted insert");
            Require(store.Get(1) == changed, "Read uncommitted update");
            Require(SetEvent(ready) != FALSE, "Signal open transaction");
            CloseHandle(ready);
            Sleep(INFINITE);
            return 1;
        }

        const TestDirectory directory(L"recovery");
        const std::wstring name = L"Local\\AtomDL-Recovery-" + std::to_wstring(GetCurrentProcessId());
        HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
        Require(ready != nullptr, "Create recovery event");
        ChildProcess child(argv[0], L"\"" + directory.path.wstring() + L"\" \"" + name + L"\"");
        HANDLE handles[] = {ready, child.Handle()};
        const DWORD result = WaitForMultipleObjects(2, handles, FALSE, 30000);
        CloseHandle(ready);
        Require(result == WAIT_OBJECT_0, "Child did not reach open transaction");
        child.Kill();

        const auto start = std::chrono::steady_clock::now();
        EsentDatabase database(DatabasePaths::Create(directory.path));
        const auto opened = std::chrono::steady_clock::now();
        {
            storage::DownloadStore store(database);
            storage::DownloadRecord expected = PersistentSample(0);
            expected.id = 1;
            Require(store.Enumerate() == std::vector<storage::DownloadRecord>{expected},
                    "Committed record survives and uncommitted mutations roll back");
        }
        database.Close();
        std::cout << "terminated_process=passed committed_survived=passed uncommitted_insert_rolled_back=passed "
                     "uncommitted_update_rolled_back=passed recovery_open_ms="
                  << std::chrono::duration<double, std::milli>(opened - start).count() << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
