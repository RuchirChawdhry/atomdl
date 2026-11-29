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
        constexpr wchar_t version[] = L"1";
        CheckJet(JetPrepareUpdate(session, table, JET_prepInsert), "Prepare schema version");
        CheckJet(JetSetColumn(session, table, key, versionKey,
                              sizeof(versionKey) - sizeof(wchar_t), 0, nullptr), "Set metadata key");
        CheckJet(JetSetColumn(session, table, value, version,
                              sizeof(version) - sizeof(wchar_t), 0, nullptr), "Set schema version");
        CheckJet(JetUpdate(session, table, nullptr, 0, nullptr), "Insert schema version");
    }
    else
        CheckJet(result, "Open Metadata");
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
