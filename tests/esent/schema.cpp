#include "EsentDatabase.h"
#include "DownloadStore.h"
#include "EsentError.h"
#include "TestDirectory.h"
#include <iostream>
#include <string_view>

struct ExpectedColumn
{
    const char* name;
    JET_COLTYP type;
    unsigned short codePage;
    JET_GRBIT flags;
};

JET_COLUMNID VerifyColumn(JET_SESID session, JET_TABLEID table, const ExpectedColumn& expected)
{
    JET_COLUMNDEF column{};
    column.cbStruct = sizeof(column);
    CheckJet(JetGetTableColumnInfoA(session, table, expected.name, &column, sizeof(column),
                                    JET_ColInfo), expected.name);
    if (column.coltyp != expected.type || column.cp != expected.codePage ||
        (column.grbit & expected.flags) != expected.flags)
        throw std::runtime_error(std::string("Unexpected column definition: ") + expected.name);
    return column.columnid;
}

void VerifySchema(EsentDatabase& database)
{
    const JET_SESID session = database.Session();
    JET_TABLEID table = JET_tableidNil;
    CheckJet(JetOpenTableA(session, database.Handle(), "Downloads", nullptr, 0, 0, &table), "Downloads");
    const ExpectedColumn downloads[] = {
        {"Id", JET_coltypLong, 0, JET_bitColumnAutoincrement | JET_bitColumnNotNULL},
        {"Url", JET_coltypLongText, 1200, 0}, {"Filename", JET_coltypLongText, 1200, 0},
        {"DestinationPath", JET_coltypLongText, 1200, 0},
        {"Status", JET_coltypUnsignedByte, 0, JET_bitColumnNotNULL},
        {"TotalBytes", JET_coltypLongLong, 0, 0},
        {"DownloadedBytes", JET_coltypLongLong, 0, JET_bitColumnNotNULL},
        {"DateAdded", JET_coltypLongLong, 0, JET_bitColumnNotNULL},
        {"DateStarted", JET_coltypLongLong, 0, 0}, {"DateCompleted", JET_coltypLongLong, 0, 0},
        {"DateModified", JET_coltypLongLong, 0, JET_bitColumnNotNULL},
        {"ErrorCode", JET_coltypLong, 0, 0},
        {"BitsJobId", JET_coltypGUID, 0, 0}, {"BitsState", JET_coltypLong, 0, 0},
        {"BitsPriority", JET_coltypUnsignedByte, 0, 0}, {"BitsErrorContext", JET_coltypLong, 0, 0},
        {"BitsErrorCount", JET_coltypLong, 0, 0}, {"Engine", JET_coltypUnsignedByte, 0, 0}, {"WinHttpValidator", JET_coltypLongText, 1200, 0}, {"WinHttpSegments", JET_coltypUnsignedByte, 0, 0}, {"WinHttpBytesPerSecond", JET_coltypLongLong, 0, 0}};
    for (const ExpectedColumn& column : downloads)
        VerifyColumn(session, table, column);
    const char* indexes[] = {"Primary", "ByStatus", "ByDateAdded", "BySize", "ByDownloaded", "ByBitsJobId"};
    for (const char* index : indexes)
        CheckJet(JetSetCurrentIndexA(session, table, index), index);
    CheckJet(JetCloseTable(session, table), "Close Downloads");

    CheckJet(JetOpenTableA(session, database.Handle(), "Metadata", nullptr, 0, 0, &table), "Metadata");
    const JET_COLUMNID key = VerifyColumn(session, table, {"Key", JET_coltypText, 1200, JET_bitColumnNotNULL});
    const JET_COLUMNID value = VerifyColumn(session, table, {"Value", JET_coltypLongText, 1200, 0});
    CheckJet(JetMove(session, table, JET_MoveFirst, 0), "First metadata row");
    wchar_t name[64]{};
    wchar_t version[16]{};
    unsigned long nameBytes = 0, versionBytes = 0;
    CheckJet(JetRetrieveColumn(session, table, key, name, sizeof(name), &nameBytes, 0, nullptr), "Read metadata key");
    CheckJet(JetRetrieveColumn(session, table, value, version, sizeof(version), &versionBytes, 0, nullptr), "Read metadata value");
    if (std::wstring_view(name, nameBytes / sizeof(wchar_t)) != L"SchemaVersion" ||
        std::wstring_view(version, versionBytes / sizeof(wchar_t)) != L"4" ||
        JetMove(session, table, JET_MoveNext, 0) != JET_errNoCurrentRecord)
        throw std::runtime_error("Unexpected schema metadata");
    CheckJet(JetCloseTable(session, table), "Close Metadata");
}

int main()
{
    try
    {
        const TestDirectory directory(L"schema");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        // Reconstruct a v1 database with an existing row, then run the normal migration.
        storage::DownloadRecord original;
        original.url = L"https://example.com/legacy.zip";
        original.filename = L"legacy.zip";
        {
            EsentDatabase database(paths);
            {
                storage::DownloadStore store(database);
                original.id = store.Insert(original);
            }
            const JET_SESID session = database.Session();
            JET_TABLEID table = JET_tableidNil;
            CheckJet(JetOpenTableA(session, database.Handle(), "Downloads", nullptr, 0, 0, &table), "Open legacy downloads");
            CheckJet(JetDeleteIndexA(session, table, "ByBitsJobId"), "Delete v2 index");
            const char* names[] = {"BitsJobId", "BitsState", "BitsPriority", "BitsErrorContext", "BitsErrorCount", "Engine", "WinHttpValidator", "WinHttpSegments", "WinHttpBytesPerSecond"};
            for (const char* name : names)
                CheckJet(JetDeleteColumnA(session, table, name), "Delete v2 column");
            CheckJet(JetCloseTable(session, table), "Close legacy downloads");
            CheckJet(JetOpenTableA(session, database.Handle(), "Metadata", nullptr, 0, 0, &table), "Open metadata");
            const JET_COLUMNID value = VerifyColumn(session, table, {"Value", JET_coltypLongText, 1200, 0});
            CheckJet(JetMove(session, table, JET_MoveFirst, 0), "Find metadata");
            CheckJet(JetBeginTransaction(session), "Begin legacy version transaction");
            CheckJet(JetPrepareUpdate(session, table, JET_prepReplace), "Prepare legacy version");
            constexpr wchar_t old[] = L"1";
            CheckJet(JetSetColumn(session, table, value, old, sizeof(wchar_t), 0, nullptr), "Set legacy version");
            CheckJet(JetUpdate(session, table, nullptr, 0, nullptr), "Update legacy version");
            CheckJet(JetCommitTransaction(session, 0), "Commit legacy version");
            CheckJet(JetCloseTable(session, table), "Close metadata");
            database.Close();
        }
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            EsentDatabase database(paths);
            VerifySchema(database);
            {
                storage::DownloadStore store(database);
                if (attempt == 0)
                {
                    if (store.Get(original.id) != original)
                        throw std::runtime_error("Legacy record changed");
                    GUID id{};
                    if (FAILED(CoCreateGuid(&id))) throw std::runtime_error("GUID");
                    original.bitsJobId = id;
                    original.bitsState = 3;
                    original.bitsPriority = 1;
                    original.bitsErrorCount = 0;
                    if (!store.Update(original)) throw std::runtime_error("Associate GUID");
                }
                if (store.GetByBitsId(*original.bitsJobId) != original)
                    throw std::runtime_error("GUID round trip");
            }
            database.Close();
        }
        std::cout << "tables=2 download_columns=21 metadata_columns=2 schema_version=4 download_indexes=6 legacy_migration=passed guid_roundtrip=passed reopen=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
