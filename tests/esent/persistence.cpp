#include "DownloadStore.h"
#include "TestDirectory.h"
#include "ChildProcess.h"
#include "PersistentSample.h"
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (argc == 3)
        {
            EsentDatabase database(DatabasePaths::Create(argv[2]));
            {
                storage::DownloadStore store(database);
                if (std::wstring_view(argv[1]) == L"write")
                {
                    Require(database.Created(), "New database");
                    for (int i = 0; i < 2; ++i)
                        Require(store.Insert(PersistentSample(i)) == i + 1, "Generated ID");
                }
                else
                {
                    Require(!database.Created(), "Existing database");
                    std::vector<storage::DownloadRecord> expected;
                    for (int i = 0; i < 2; ++i)
                    {
                        storage::DownloadRecord record = PersistentSample(i);
                        record.id = i + 1;
                        expected.push_back(record);
                        Require(store.Get(record.id) == record, "Exact primary record");
                    }
                    Require(store.Enumerate() == expected, "Exact persisted catalog");
                }
            }
            database.Close();
            return 0;
        }

        const TestDirectory directory(L"restart");
        const std::wstring path = L" \"" + directory.path.wstring() + L"\"";
        ChildProcess writer(argv[0], L"write" + path);
        writer.Wait();
        ChildProcess reader(argv[0], L"read" + path);
        reader.Wait();
        std::cout << "restart_processes=2 persisted_records=2 exact_fields=passed unicode=passed nulls=passed long_text=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
