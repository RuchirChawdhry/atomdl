#include "DownloadStore.h"
#include "EsentError.h"
#include "StorageTransaction.h"

namespace storage
{
DownloadStore::DownloadStore(EsentDatabase& database) : session(database.Session())
{
    CheckJet(JetOpenTableA(session, database.Handle(), "Downloads", nullptr, 0, 0, &table),
             "Open Downloads");
    const char* names[] = {"Id", "Url", "Filename", "DestinationPath", "Status", "TotalBytes",
        "DownloadedBytes", "DateAdded", "DateStarted", "DateCompleted", "DateModified", "ErrorCode",
        "BitsJobId", "BitsState", "BitsPriority", "BitsErrorContext", "BitsErrorCount", "Engine", "WinHttpValidator", "WinHttpSegments", "WinHttpBytesPerSecond"};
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
    SetOptional(BitsJobId, record.bitsJobId);
    SetOptional(BitsState, record.bitsState);
    SetOptional(BitsPriority, record.bitsPriority);
    SetOptional(BitsErrorContext, record.bitsErrorContext);
    SetOptional(BitsErrorCount, record.bitsErrorCount);
    Set(Engine, static_cast<std::uint8_t>(record.engine));
    SetText(WinHttpValidator, record.winHttpValidator);
    Set(WinHttpSegments, record.winHttpSegments);
    Set(WinHttpBytesPerSecond, record.winHttpBytesPerSecond);
}

std::int32_t DownloadStore::Insert(const DownloadRecord& record)
{
    StorageTransaction transaction(session);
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

bool DownloadStore::Seek(std::int32_t id)
{
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Select primary index");
    CheckJet(JetMakeKey(session, table, &id, sizeof(id), JET_bitNewKey), "Make ID key");
    const JET_ERR result = JetSeek(session, table, JET_bitSeekEQ);
    if (result == JET_errRecordNotFound)
        return false;
    CheckJet(result, "Seek ID");
    return true;
}

template<class T> std::optional<T> DownloadStore::ReadOptional(Column column)
{
    T value{};
    unsigned long bytes = 0;
    const JET_ERR result = JetRetrieveColumn(session, table, columns[column], &value,
                                             sizeof(value), &bytes, 0, nullptr);
    if (result == JET_wrnColumnNull)
        return std::nullopt;
    CheckJet(result, "Retrieve numeric value");
    if (bytes != sizeof(value))
        throw std::runtime_error("Unexpected numeric column length");
    return value;
}

template<class T> T DownloadStore::ReadValue(Column column)
{
    return ReadOptional<T>(column).value();
}

std::wstring DownloadStore::ReadText(Column column)
{
    unsigned long bytes = 0;
    const JET_ERR result = JetRetrieveColumn(session, table, columns[column],
                                             nullptr, 0, &bytes, 0, nullptr);
    CheckJet(result, "Get text length");
    if (result == JET_wrnColumnNull || bytes == 0)
        return {};
    std::wstring text(bytes / sizeof(wchar_t), L'\0');
    CheckJet(JetRetrieveColumn(session, table, columns[column], text.data(),
                              bytes, nullptr, 0, nullptr), "Retrieve Unicode text");
    return text;
}

DownloadRecord DownloadStore::Read()
{
    DownloadRecord record;
    record.id = ReadValue<std::int32_t>(Id);
    record.url = ReadText(Url);
    record.filename = ReadText(Filename);
    record.destinationPath = ReadText(DestinationPath);
    record.status = static_cast<DownloadStatus>(ReadValue<std::uint8_t>(Status));
    record.totalBytes = ReadOptional<std::int64_t>(TotalBytes);
    record.downloadedBytes = ReadValue<std::int64_t>(DownloadedBytes);
    record.dateAdded = ReadValue<std::int64_t>(DateAdded);
    record.dateStarted = ReadOptional<std::int64_t>(DateStarted);
    record.dateCompleted = ReadOptional<std::int64_t>(DateCompleted);
    record.dateModified = ReadValue<std::int64_t>(DateModified);
    record.errorCode = ReadOptional<std::int32_t>(ErrorCode);
    record.bitsJobId = ReadOptional<GUID>(BitsJobId);
    record.bitsState = ReadOptional<std::int32_t>(BitsState);
    record.bitsPriority = ReadOptional<std::uint8_t>(BitsPriority);
    record.bitsErrorContext = ReadOptional<std::int32_t>(BitsErrorContext);
    record.bitsErrorCount = ReadOptional<std::int32_t>(BitsErrorCount);
    record.engine = static_cast<transfer::Engine>(ReadOptional<std::uint8_t>(Engine).value_or(static_cast<std::uint8_t>(transfer::Engine::Bits)));
    record.winHttpValidator = ReadText(WinHttpValidator);
    record.winHttpSegments = ReadOptional<std::uint8_t>(WinHttpSegments).value_or(1);
    record.winHttpBytesPerSecond = ReadOptional<std::int64_t>(WinHttpBytesPerSecond).value_or(0);
    return record;
}

std::optional<DownloadRecord> DownloadStore::Get(std::int32_t id)
{
    StorageTransaction transaction(session);
    std::optional<DownloadRecord> record;
    if (Seek(id))
        record = Read();
    transaction.Commit();
    return record;
}
std::optional<DownloadRecord> DownloadStore::GetByBitsId(const GUID& id)
{
    StorageTransaction transaction(session);
    CheckJet(JetSetCurrentIndexA(session, table, "ByBitsJobId"), "Select BITS GUID index");
    CheckJet(JetMakeKey(session, table, &id, sizeof(id), JET_bitNewKey), "BITS GUID key");
    const JET_ERR result = JetSeek(session, table, JET_bitSeekEQ);
    std::optional<DownloadRecord> record;
    if (result != JET_errRecordNotFound)
    {
        CheckJet(result, "Seek BITS GUID");
        record = Read();
    }
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Reset primary index");
    transaction.Commit();
    return record;
}

std::vector<DownloadRecord> DownloadStore::ReadAll(JET_ERR position, long direction)
{
    std::vector<DownloadRecord> records;
    while (position != JET_errNoCurrentRecord)
    {
        CheckJet(position, "Move download cursor");
        records.push_back(Read());
        position = JetMove(session, table, direction, 0);
    }
    return records;
}

std::vector<DownloadRecord> DownloadStore::Enumerate()
{
    StorageTransaction transaction(session);
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Select primary index");
    std::vector<DownloadRecord> records = ReadAll(
        JetMove(session, table, JET_MoveFirst, 0), JET_MoveNext);
    transaction.Commit();
    return records;
}
bool DownloadStore::Update(const DownloadRecord& record)
{
    StorageTransaction transaction(session);
    if (!Seek(record.id))
    {
        transaction.Commit();
        return false;
    }

    CheckJet(JetPrepareUpdate(session, table, JET_prepReplace), "Prepare update");
    try
    {
        WriteFields(record);
        CheckJet(JetUpdate(session, table, nullptr, 0, nullptr), "Update download");
        transaction.Commit();
        return true;
    }
    catch (...)
    {
        JetPrepareUpdate(session, table, JET_prepCancel);
        throw;
    }
}
bool DownloadStore::Delete(std::int32_t id)
{
    StorageTransaction transaction(session);
    if (!Seek(id))
    {
        transaction.Commit();
        return false;
    }
    CheckJet(JetDelete(session, table), "Delete download");
    transaction.Commit();
    return true;
}
std::vector<DownloadRecord> DownloadStore::ByStatus(DownloadStatus status)
{
    StorageTransaction transaction(session);
    CheckJet(JetSetCurrentIndexA(session, table, "ByStatus"), "Select ByStatus");
    const std::uint8_t key = static_cast<std::uint8_t>(status);
    CheckJet(JetMakeKey(session, table, &key, sizeof(key),
                        JET_bitNewKey | JET_bitFullColumnStartLimit), "Status lower bound");
    const JET_ERR position = JetSeek(session, table, JET_bitSeekGE);
    std::vector<DownloadRecord> records;
    if (position != JET_errRecordNotFound)
    {
        CheckJet(position, "Seek status");
        if (ReadValue<std::uint8_t>(Status) == key)
        {
            CheckJet(JetMakeKey(session, table, &key, sizeof(key),
                                JET_bitNewKey | JET_bitFullColumnEndLimit), "Status upper bound");
            CheckJet(JetSetIndexRange(session, table, JET_bitRangeUpperLimit | JET_bitRangeInclusive),
                     "Set status range");
            records = ReadAll(JET_errSuccess, JET_MoveNext);
        }
    }
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Reset primary index");
    transaction.Commit();
    return records;
}

std::vector<DownloadRecord> DownloadStore::Ordered(DownloadOrder order, bool descending)
{
    StorageTransaction transaction(session);
    const char* index = "ByDateAdded";
    switch (order)
    {
    case DownloadOrder::DateAdded: break;
    case DownloadOrder::TotalBytes: index = "BySize"; break;
    case DownloadOrder::DownloadedBytes: index = "ByDownloaded"; break;
    }
    CheckJet(JetSetCurrentIndexA(session, table, index), index);
    std::vector<DownloadRecord> records = ReadAll(
        JetMove(session, table, descending ? JET_MoveLast : JET_MoveFirst, 0),
        descending ? JET_MovePrevious : JET_MoveNext);
    CheckJet(JetSetCurrentIndexA(session, table, nullptr), "Reset primary index");
    transaction.Commit();
    return records;
}
}
