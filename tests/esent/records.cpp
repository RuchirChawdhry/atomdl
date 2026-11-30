#include "DownloadStore.h"
#include "EsentError.h"
#include "TestDirectory.h"
#include "StorageTransaction.h"
#include <iostream>
#include <stdexcept>
#include <string_view>

using storage::DownloadRecord;
using storage::DownloadStore;

void Require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

DownloadRecord Sample()
{
    DownloadRecord record;
    record.url = L"https://example.com/\u0928\u092e\u0938\u094d\u0924\u0947/\u8cc7\u6599.zip";
    record.filename = L"\u8cc7\u6599-\U0001F680.zip";
    record.destinationPath = L"C:\\Downloads\\\u8cc7\u6599-\U0001F680.zip";
    record.totalBytes = 9876543210LL;
    record.downloadedBytes = 4294967297LL;
    record.dateAdded = 134405280000000000LL;
    record.dateModified = 134405280010000000LL;
    return record;
}

void TestInsert(EsentDatabase& database)
{
    DownloadStore store(database);
    const DownloadRecord record = Sample();
    const std::int32_t first = store.Insert(record);
    const std::int32_t second = store.Insert(record);
    Require(first > 0 && second > first, "Autoincrement IDs");

    const JET_SESID session = database.Session();
    JET_TABLEID table = JET_tableidNil;
    CheckJet(JetOpenTableA(session, database.Handle(), "Downloads", nullptr, 0, 0, &table), "Open raw cursor");
    CheckJet(JetSetCurrentIndexA(session, table, "Primary"), "Primary");
    CheckJet(JetMakeKey(session, table, &first, sizeof(first), JET_bitNewKey), "Make ID key");
    CheckJet(JetSeek(session, table, JET_bitSeekEQ), "Seek inserted record");
    const char* names[] = {"Url", "Filename", "DestinationPath"};
    const std::wstring* values[] = {&record.url, &record.filename, &record.destinationPath};
    for (std::size_t index = 0; index < 3; ++index)
    {
        JET_COLUMNDEF column{};
        column.cbStruct = sizeof(column);
        CheckJet(JetGetTableColumnInfoA(session, table, names[index], &column, sizeof(column), JET_ColInfo), names[index]);
        wchar_t buffer[512]{};
        unsigned long bytes = 0;
        CheckJet(JetRetrieveColumn(session, table, column.columnid, buffer, sizeof(buffer), &bytes, 0, nullptr), names[index]);
        Require(std::wstring_view(buffer, bytes / sizeof(wchar_t)) == *values[index], names[index]);
    }
    JET_COLUMNDEF column{};
    column.cbStruct = sizeof(column);
    CheckJet(JetGetTableColumnInfoA(session, table, "TotalBytes", &column, sizeof(column), JET_ColInfo), "TotalBytes");
    std::int64_t total = 0;
    CheckJet(JetRetrieveColumn(session, table, column.columnid, &total, sizeof(total), nullptr, 0, nullptr), "TotalBytes");
    Require(total == *record.totalBytes, "64-bit total");
    CheckJet(JetCloseTable(session, table), "Close raw cursor");
    std::cout << "inserted_ids=" << first << ',' << second << " unicode=exact total_bytes=" << total << '\n';
}

void TestGet(EsentDatabase& database)
{
    DownloadStore store(database);
    DownloadRecord record = Sample();
    record.id = store.Insert(record);
    Require(store.Get(record.id) == record, "Full Unicode and numeric round trip");
    Require(!store.Get(-1), "Missing primary key");

    DownloadRecord unknown = Sample();
    unknown.engine = transfer::Engine::WinHttp;
    unknown.winHttpSegments = 4;
    unknown.winHttpBytesPerSecond = 123456;
    unknown.winHttpValidator = L"\"fixture\"";
    unknown.totalBytes.reset();
    unknown.downloadedBytes = 0;
    unknown.destinationPath.clear();
    unknown.id = store.Insert(unknown);
    Require(store.Get(unknown.id) == unknown, "Nullable size and empty text");

    DownloadRecord longText = Sample();
    longText.url += std::wstring(12000, L'x');
    longText.id = store.Insert(longText);
    Require(store.Get(longText.id) == longText, "Long Unicode value");
    std::cout << "retrieved=3 exact_round_trip=passed nulls=passed missing=passed long_text=passed\n";
}

void TestEnumerate(EsentDatabase& database)
{
    DownloadStore store(database);
    Require(store.Enumerate().empty(), "Empty catalog");
    std::vector<DownloadRecord> expected;
    for (int index = 0; index < 5; ++index)
    {
        DownloadRecord record = Sample();
        record.filename = L"record-" + std::to_wstring(index) + L".zip";
        record.id = store.Insert(record);
        expected.push_back(record);
    }
    Require(store.Enumerate() == expected, "Primary cursor traversal");
    Require(store.Get(expected[2].id) == expected[2], "Seek after enumeration");
    Require(store.Enumerate() == expected, "Enumeration after seek");
    std::cout << "enumerated=5 empty=passed exact_order=passed cursor_reuse=passed\n";
}

void TestUpdate(EsentDatabase& database)
{
    DownloadStore store(database);
    DownloadRecord record = Sample();
    record.id = store.Insert(record);
    const std::int32_t id = record.id;
    const DownloadRecord other = [&store]() {
        DownloadRecord value = Sample();
        value.id = store.Insert(value);
        return value;
    }();
    record.status = DownloadStatus::Downloading;
    record.dateStarted = record.dateAdded + 10000000;
    record.dateModified = *record.dateStarted;
    record.downloadedBytes = 6543210987LL;
    Require(store.Update(record), "Update active download");
    Require(store.Get(id) == record, "Updated fields");
    record.status = DownloadStatus::Completed;
    record.downloadedBytes = *record.totalBytes;
    record.dateCompleted = record.dateModified + 10000000;
    record.dateModified = *record.dateCompleted;
    record.errorCode = 0;
    Require(store.Update(record) && store.Get(id) == record, "Complete download");
    record.errorCode.reset();
    record.dateCompleted.reset();
    record.totalBytes.reset();
    record.destinationPath.clear();
    Require(store.Update(record) && store.Get(id) == record, "Clear nullable values");
    Require(store.Get(other.id) == other, "Other record unchanged");
    record.id = -1;
    Require(!store.Update(record), "Missing update target");
    std::cout << "updates=3 stable_id=passed null_reset=passed missing=passed isolation=passed\n";
}

void TestDelete(EsentDatabase& database)
{
    DownloadStore store(database);
    DownloadRecord first = Sample();
    first.id = store.Insert(first);
    DownloadRecord second = Sample();
    second.id = store.Insert(second);
    Require(store.Delete(first.id), "Delete existing ID");
    Require(!store.Get(first.id) && !store.Delete(first.id), "Deleted ID absent");
    Require(store.Enumerate() == std::vector<DownloadRecord>{second}, "Other record unchanged");
    DownloadRecord third = Sample();
    third.id = store.Insert(third);
    Require(third.id > second.id, "ID not reused");
    Require(store.Delete(second.id) && store.Delete(third.id), "Delete remaining records");
    Require(store.Enumerate().empty(), "Empty after deletion");
    std::cout << "deleted=3 missing=passed stable_ids=passed empty=passed\n";
}

void TestTransactions(EsentDatabase& database)
{
    DownloadStore store(database);
    DownloadRecord original = Sample();
    original.id = store.Insert(original);
    DownloadRecord removable = Sample();
    removable.id = store.Insert(removable);
    DownloadRecord changed = original;
    changed.status = DownloadStatus::Failed;
    changed.errorCode = 123;
    std::int32_t rolledBack = 0;
    {
        storage::StorageTransaction group(database.Session());
        rolledBack = store.Insert(Sample());
        Require(store.Update(changed) && store.Delete(removable.id), "Grouped mutations");
        Require(store.Get(rolledBack).has_value() && store.Get(original.id) == changed &&
                !store.Get(removable.id), "Read own transaction");
        group.Rollback();
    }
    Require(!store.Get(rolledBack) && store.Get(original.id) == original &&
            store.Get(removable.id) == removable, "Rollback all mutations");

    std::int32_t implicit = 0;
    {
        storage::StorageTransaction group(database.Session());
        implicit = store.Insert(Sample());
    }
    Require(!store.Get(implicit), "Rollback on scope exit");

    std::int32_t committed = 0;
    {
        storage::StorageTransaction group(database.Session());
        committed = store.Insert(Sample());
        Require(store.Update(changed) && store.Delete(removable.id), "Second group");
        group.Commit();
    }
    Require(store.Get(committed).has_value() && store.Get(original.id) == changed &&
            !store.Get(removable.id), "Commit all mutations");
    std::cout << "grouped_insert_update_delete=passed explicit_rollback=passed scope_rollback=passed commit=passed\n";
}

std::vector<std::int32_t> Ids(const std::vector<DownloadRecord>& records)
{
    std::vector<std::int32_t> ids;
    for (const DownloadRecord& record : records)
        ids.push_back(record.id);
    return ids;
}

void TestQueries(EsentDatabase& database)
{
    DownloadStore store(database);
    Require(store.ByStatus(DownloadStatus::Queued).empty(), "Empty status range");
    Require(store.Ordered(storage::DownloadOrder::DateAdded).empty(), "Empty date index");

    DownloadRecord a = Sample();
    a.status = DownloadStatus::Completed;
    a.dateAdded = 30; a.totalBytes = 9000000000LL; a.downloadedBytes = 9000000000LL;
    a.id = store.Insert(a);
    DownloadRecord b = Sample();
    b.status = DownloadStatus::Queued;
    b.dateAdded = 10; b.totalBytes.reset(); b.downloadedBytes = 0;
    b.id = store.Insert(b);
    DownloadRecord c = Sample();
    c.status = DownloadStatus::Completed;
    c.dateAdded = 20; c.totalBytes = 100; c.downloadedBytes = 100;
    c.id = store.Insert(c);
    DownloadRecord d = Sample();
    d.status = DownloadStatus::Paused;
    d.dateAdded = 20; d.totalBytes = 100; d.downloadedBytes = 50;
    d.id = store.Insert(d);

    Require(Ids(store.ByStatus(DownloadStatus::Completed)) ==
            std::vector<std::int32_t>{a.id, c.id}, "Compound status range");
    Require(Ids(store.ByStatus(DownloadStatus::Queued)) ==
            std::vector<std::int32_t>{b.id}, "First status range");
    Require(Ids(store.ByStatus(DownloadStatus::Paused)) ==
            std::vector<std::int32_t>{d.id}, "Middle status range");
    Require(store.ByStatus(DownloadStatus::Downloading).empty() &&
            store.ByStatus(DownloadStatus::Cancelled).empty(), "Missing status ranges");

    Require(Ids(store.Ordered(storage::DownloadOrder::DateAdded)) ==
            std::vector<std::int32_t>{b.id, c.id, d.id, a.id}, "Date order and ID tie breaker");
    Require(Ids(store.Ordered(storage::DownloadOrder::DateAdded, true)) ==
            std::vector<std::int32_t>{a.id, d.id, c.id, b.id}, "Reverse date order");
    Require(Ids(store.Ordered(storage::DownloadOrder::TotalBytes)) ==
            std::vector<std::int32_t>{b.id, c.id, d.id, a.id}, "Nullable size order");
    Require(Ids(store.Ordered(storage::DownloadOrder::TotalBytes, true)) ==
            std::vector<std::int32_t>{a.id, d.id, c.id, b.id}, "Reverse size order");
    Require(Ids(store.Ordered(storage::DownloadOrder::DownloadedBytes)) ==
            std::vector<std::int32_t>{b.id, d.id, c.id, a.id}, "Downloaded size order");

    b.status = DownloadStatus::Completed;
    Require(store.Update(b), "Update indexed status");
    Require(Ids(store.ByStatus(DownloadStatus::Completed)) ==
            std::vector<std::int32_t>{a.id, b.id, c.id}, "Updated index range");
    Require(store.Delete(c.id), "Delete indexed row");
    Require(Ids(store.ByStatus(DownloadStatus::Completed)) ==
            std::vector<std::int32_t>{a.id, b.id}, "Deleted row absent from index");
    Require(store.Get(d.id) == d, "Primary seek after range");
    Require(Ids(store.Enumerate()) == std::vector<std::int32_t>{a.id, b.id, d.id}, "Primary traversal after range");
    std::cout << "native_status_ranges=passed date_order=passed size_order=passed downloaded_order=passed "
                 "null_order=passed index_mutations=passed cursor_reuse=passed\n";
}

int main(int argc, char** argv)
{
    try
    {
        Require(argc == 2, "Specify test");
        const TestDirectory directory(L"records");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        EsentDatabase database(paths);
        const std::string_view scenario(argv[1]);
        if (scenario == "insert")
            TestInsert(database);
        else if (scenario == "get")
            TestGet(database);
        else if (scenario == "enumerate")
            TestEnumerate(database);
        else if (scenario == "update")
            TestUpdate(database);
        else if (scenario == "delete")
            TestDelete(database);
        else if (scenario == "transactions")
            TestTransactions(database);
        else if (scenario == "queries")
            TestQueries(database);
        else
            throw std::runtime_error("Unknown test");
        database.Close();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
