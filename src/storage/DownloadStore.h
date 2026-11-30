#pragma once
#include "EsentDatabase.h"
#include "DownloadRecord.h"
#include <array>
#include <optional>
#include <vector>

namespace storage
{
enum class DownloadOrder { DateAdded, TotalBytes, DownloadedBytes };

class DownloadStore final
{
public:
    explicit DownloadStore(EsentDatabase& database);
    ~DownloadStore();
    DownloadStore(const DownloadStore&) = delete;
    DownloadStore& operator=(const DownloadStore&) = delete;

    std::int32_t Insert(const DownloadRecord& record);
    std::optional<DownloadRecord> Get(std::int32_t id);
    std::optional<DownloadRecord> GetByBitsId(const GUID& id);
    std::vector<DownloadRecord> Enumerate();
    bool Update(const DownloadRecord& record);
    bool Delete(std::int32_t id);
    std::vector<DownloadRecord> ByStatus(DownloadStatus status);
    std::vector<DownloadRecord> Ordered(DownloadOrder order, bool descending = false);

private:
    enum Column : std::size_t { Id, Url, Filename, DestinationPath, Status, TotalBytes,
        DownloadedBytes, DateAdded, DateStarted, DateCompleted, DateModified, ErrorCode, BitsJobId, BitsState, BitsPriority, BitsErrorContext, BitsErrorCount, Engine, WinHttpValidator, WinHttpSegments, WinHttpBytesPerSecond, Count };
    JET_SESID session;
    JET_TABLEID table = JET_tableidNil;
    std::array<JET_COLUMNID, Count> columns{};

    bool Seek(std::int32_t id);
    DownloadRecord Read();
    std::vector<DownloadRecord> ReadAll(JET_ERR position, long direction);
    std::wstring ReadText(Column column);
    template<class T> T ReadValue(Column column);
    template<class T> std::optional<T> ReadOptional(Column column);
    void WriteFields(const DownloadRecord& record);
    void SetText(Column column, const std::wstring& value);
    template<class T> void Set(Column column, const T& value);
    template<class T> void SetOptional(Column column, const std::optional<T>& value);
};
}
