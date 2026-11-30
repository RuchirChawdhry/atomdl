#include "Schema.h"
#include "EsentError.h"

namespace
{
JET_COLUMNID AddColumn(JET_SESID session, JET_TABLEID table, const char* name,
                       JET_COLTYP type, JET_GRBIT flags = 0,
                       unsigned short codePage = 0, unsigned long maxBytes = 0)
{
    JET_COLUMNDEF column{};
    column.cbStruct = sizeof(column);
    column.coltyp = type;
    column.cp = codePage;
    column.cbMax = maxBytes;
    column.grbit = flags;
    JET_COLUMNID id = 0;
    CheckJet(JetAddColumnA(session, table, name, &column, nullptr, 0, &id), name);
    return id;
}

void EnsureIndex(JET_SESID session, JET_TABLEID table, const char* name,
                 const char* key, unsigned long length, JET_GRBIT flags)
{
    const JET_ERR result = JetSetCurrentIndexA(session, table, name);
    if (result == JET_errIndexNotFound)
        CheckJet(JetCreateIndexA(session, table, name, flags, key, length, 0), name);
    else
        CheckJet(result, name);
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Reset index");
}

void EnsureColumn(JET_SESID session, JET_TABLEID table, const char* name, JET_COLTYP type, unsigned short codePage = 0)
{
    JET_COLUMNDEF definition{};
    definition.cbStruct = sizeof(definition);
    const JET_ERR result = JetGetTableColumnInfoA(session, table, name, &definition,
        sizeof(definition), JET_ColInfo);
    if (result == JET_errColumnNotFound)
        AddColumn(session, table, name, type, 0, codePage);
    else
        CheckJet(result, name);
}

void EnsureDownloads(JET_SESID session, JET_DBID database)
{
    JET_TABLEID table = JET_tableidNil;
    const JET_ERR result = JetOpenTableA(session, database, "Downloads", nullptr, 0, 0, &table);
    if (result == JET_errObjectNotFound)
    {
        CheckJet(JetCreateTableA(session, database, "Downloads", 0, 0, &table), "Create Downloads");
        AddColumn(session, table, "Id", JET_coltypLong, JET_bitColumnAutoincrement | JET_bitColumnNotNULL);
        AddColumn(session, table, "Url", JET_coltypLongText, 0, 1200);
        AddColumn(session, table, "Filename", JET_coltypLongText, 0, 1200);
        AddColumn(session, table, "DestinationPath", JET_coltypLongText, 0, 1200);
        AddColumn(session, table, "Status", JET_coltypUnsignedByte, JET_bitColumnNotNULL);
        AddColumn(session, table, "TotalBytes", JET_coltypLongLong);
        AddColumn(session, table, "DownloadedBytes", JET_coltypLongLong, JET_bitColumnNotNULL);
        AddColumn(session, table, "DateAdded", JET_coltypLongLong, JET_bitColumnNotNULL);
        AddColumn(session, table, "DateStarted", JET_coltypLongLong);
        AddColumn(session, table, "DateCompleted", JET_coltypLongLong);
        AddColumn(session, table, "DateModified", JET_coltypLongLong, JET_bitColumnNotNULL);
        AddColumn(session, table, "ErrorCode", JET_coltypLong);
    }
    else
        CheckJet(result, "Open Downloads");
    EnsureColumn(session, table, "BitsJobId", JET_coltypGUID);
    EnsureColumn(session, table, "BitsState", JET_coltypLong);
    EnsureColumn(session, table, "BitsPriority", JET_coltypUnsignedByte);
    EnsureColumn(session, table, "BitsErrorContext", JET_coltypLong);
    EnsureColumn(session, table, "BitsErrorCount", JET_coltypLong);
    EnsureColumn(session, table, "Engine", JET_coltypUnsignedByte);
    EnsureColumn(session, table, "WinHttpValidator", JET_coltypLongText, 1200);
    EnsureColumn(session, table, "WinHttpSegments", JET_coltypUnsignedByte);
    EnsureColumn(session, table, "WinHttpBytesPerSecond", JET_coltypLongLong);
    constexpr char bitsId[] = "+BitsJobId\0";
    constexpr char primary[] = "+Id\0";
    constexpr char status[] = "+Status\0+Id\0";
    constexpr char date[] = "+DateAdded\0+Id\0";
    constexpr char size[] = "+TotalBytes\0+Id\0";
    constexpr char downloaded[] = "+DownloadedBytes\0+Id\0";
    EnsureIndex(session, table, "Primary", primary, sizeof(primary), JET_bitIndexPrimary | JET_bitIndexUnique);
    EnsureIndex(session, table, "ByStatus", status, sizeof(status), 0);
    EnsureIndex(session, table, "ByDateAdded", date, sizeof(date), 0);
    EnsureIndex(session, table, "BySize", size, sizeof(size), 0);
    EnsureIndex(session, table, "ByDownloaded", downloaded, sizeof(downloaded), 0);
    EnsureIndex(session, table, "ByBitsJobId", bitsId, sizeof(bitsId), JET_bitIndexUnique | JET_bitIndexIgnoreNull);
    CheckJet(JetCloseTable(session, table), "Close Downloads");
}

void EnsureMetadata(JET_SESID session, JET_DBID database)
{
    JET_TABLEID table = JET_tableidNil;
    const JET_ERR result = JetOpenTableA(session, database, "Metadata", nullptr, 0, 0, &table);
    if (result == JET_errObjectNotFound)
    {
        CheckJet(JetCreateTableA(session, database, "Metadata", 0, 0, &table), "Create Metadata");
        const JET_COLUMNID key = AddColumn(session, table, "Key", JET_coltypText,
                                           JET_bitColumnNotNULL, 1200, 128);
        const JET_COLUMNID value = AddColumn(session, table, "Value", JET_coltypLongText, 0, 1200);
        constexpr char indexKey[] = "+Key\0";
        CheckJet(JetCreateIndexA(session, table, "Primary", JET_bitIndexPrimary | JET_bitIndexUnique,
                                 indexKey, sizeof(indexKey), 0), "Metadata Primary");
        constexpr wchar_t versionKey[] = L"SchemaVersion";
        constexpr wchar_t version[] = L"4";
        CheckJet(JetPrepareUpdate(session, table, JET_prepInsert), "Prepare schema version");
        CheckJet(JetSetColumn(session, table, key, versionKey,
                              sizeof(versionKey) - sizeof(wchar_t), 0, nullptr), "Set metadata key");
        CheckJet(JetSetColumn(session, table, value, version,
                              sizeof(version) - sizeof(wchar_t), 0, nullptr), "Set schema version");
        CheckJet(JetUpdate(session, table, nullptr, 0, nullptr), "Insert schema version");
    }
    else
    {
        CheckJet(result, "Open Metadata");
        JET_COLUMNDEF key{}, value{};
        key.cbStruct = sizeof(key);
        value.cbStruct = sizeof(value);
        CheckJet(JetGetTableColumnInfoA(session, table, "Key", &key, sizeof(key), JET_ColInfo), "Metadata key");
        CheckJet(JetGetTableColumnInfoA(session, table, "Value", &value, sizeof(value), JET_ColInfo), "Metadata value");
        constexpr wchar_t schemaKey[] = L"SchemaVersion";
        CheckJet(JetMakeKey(session, table, schemaKey, sizeof(schemaKey) - sizeof(wchar_t), JET_bitNewKey), "Schema key");
        CheckJet(JetSeek(session, table, JET_bitSeekEQ), "Find schema version");
        wchar_t current[8]{};
        unsigned long bytes = 0;
        CheckJet(JetRetrieveColumn(session, table, value.columnid, current, sizeof(current), &bytes, 0, nullptr), "Read schema version");
        if (bytes != sizeof(wchar_t) || (current[0] != L'1' && current[0] != L'2' && current[0] != L'3' && current[0] != L'4'))
            throw std::runtime_error("Unsupported schema version");
        if (current[0] != L'4')
        {
            constexpr wchar_t next[] = L"4";
            CheckJet(JetPrepareUpdate(session, table, JET_prepReplace), "Prepare schema migration");
            CheckJet(JetSetColumn(session, table, value.columnid, next, sizeof(wchar_t), 0, nullptr), "Set schema version 4");
            CheckJet(JetUpdate(session, table, nullptr, 0, nullptr), "Migrate schema version");
        }
    }
    CheckJet(JetCloseTable(session, table), "Close Metadata");
}
}

void EnsureSchema(JET_SESID session, JET_DBID database)
{
    CheckJet(JetBeginTransaction(session), "Begin schema transaction");
    try
    {
        EnsureDownloads(session, database);
        EnsureMetadata(session, database);
        CheckJet(JetCommitTransaction(session, 0), "Commit schema transaction");
    }
    catch (...)
    {
        JetRollback(session, 0);
        throw;
    }
}
