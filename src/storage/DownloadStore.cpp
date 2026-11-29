#include "DownloadStore.h"
#include "EsentError.h"

namespace storage
{
namespace
{
class Transaction final
{
public:
    explicit Transaction(JET_SESID session) : session(session)
    {
        CheckJet(JetBeginTransaction(session), "JetBeginTransaction");
    }
    ~Transaction()
    {
        if (active)
            JetRollback(session, 0);
    }
    void Commit()
    {
        CheckJet(JetCommitTransaction(session, 0), "JetCommitTransaction");
        active = false;
    }
private:
    JET_SESID session;
    bool active = true;
};
}

DownloadStore::DownloadStore(EsentDatabase& database) : session(database.Session())
{
    CheckJet(JetOpenTableA(session, database.Handle(), "Downloads", nullptr, 0, 0, &table),
             "Open Downloads");
    const char* names[] = {"Id", "Url", "Filename", "DestinationPath", "Status", "TotalBytes",
        "DownloadedBytes", "DateAdded", "DateStarted", "DateCompleted", "DateModified", "ErrorCode"};
    try
    {
        for (std::size_t index = 0; index < columns.size(); ++index)
        {
            JET_COLUMNDEF definition{};
            definition.cbStruct = sizeof(definition);
            CheckJet(JetGetTableColumnInfoA(session, table, names[index], &definition,
                                           sizeof(definition), JET_ColInfo), names[index]);
            columns[index] = definition.columnid;
        }
    }
    catch (...)
    {
        JetCloseTable(session, table);
        throw;
    }
}

DownloadStore::~DownloadStore()
{
    JetCloseTable(session, table);
}

template<class T> void DownloadStore::Set(Column column, const T& value)
{
    CheckJet(JetSetColumn(session, table, columns[column], &value, sizeof(value), 0, nullptr),
             "JetSetColumn");
}

template<class T> void DownloadStore::SetOptional(Column column, const std::optional<T>& value)
{
    if (value)
        Set(column, *value);
    else
        CheckJet(JetSetColumn(session, table, columns[column], nullptr, 0, 0, nullptr),
                 "Set NULL");
}

void DownloadStore::SetText(Column column, const std::wstring& value)
{
    CheckJet(JetSetColumn(session, table, columns[column], value.data(),
                          static_cast<unsigned long>(value.size() * sizeof(wchar_t)),
                          value.empty() ? JET_bitSetZeroLength : 0, nullptr), "Set Unicode text");
}

void DownloadStore::WriteFields(const DownloadRecord& record)
{
    SetText(Url, record.url);
    SetText(Filename, record.filename);
    SetText(DestinationPath, record.destinationPath);
    Set(Status, static_cast<std::uint8_t>(record.status));
    SetOptional(TotalBytes, record.totalBytes);
    Set(DownloadedBytes, record.downloadedBytes);
    Set(DateAdded, record.dateAdded);
    SetOptional(DateStarted, record.dateStarted);
    SetOptional(DateCompleted, record.dateCompleted);
    Set(DateModified, record.dateModified);
    SetOptional(ErrorCode, record.errorCode);
}

std::int32_t DownloadStore::Insert(const DownloadRecord& record)
{
    Transaction transaction(session);
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Select primary index");
    CheckJet(JetPrepareUpdate(session, table, JET_prepInsert), "Prepare insert");
    try
    {
        WriteFields(record);
        unsigned char bookmark[256]{};
        unsigned long length = 0;
        CheckJet(JetUpdate(session, table, bookmark, sizeof(bookmark), &length), "Insert download");
        CheckJet(JetGotoBookmark(session, table, bookmark, length), "Goto inserted download");
        std::int32_t id = 0;
        CheckJet(JetRetrieveColumn(session, table, columns[Id], &id, sizeof(id),
                                  nullptr, 0, nullptr), "Retrieve generated ID");
        transaction.Commit();
        return id;
    }
    catch (...)
    {
        JetPrepareUpdate(session, table, JET_prepCancel);
        throw;
    }
}
}
