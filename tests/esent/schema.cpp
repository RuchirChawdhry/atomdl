#include "EsentDatabase.h"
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
        {"ErrorCode", JET_coltypLong, 0, 0}};
    for (const ExpectedColumn& column : downloads)
        VerifyColumn(session, table, column);
    const char* indexes[] = {"Primary", "ByStatus", "ByDateAdded", "BySize", "ByDownloaded"};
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
        std::wstring_view(version, versionBytes / sizeof(wchar_t)) != L"1" ||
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
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            EsentDatabase database(paths);
            VerifySchema(database);
            database.Close();
        }
        std::cout << "tables=2 download_columns=12 metadata_columns=2 schema_version=1 download_indexes=5 reopen=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
