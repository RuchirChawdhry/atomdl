#pragma once
#include "EsentDatabase.h"
#include "DownloadRecord.h"
#include <array>

namespace storage
{
class DownloadStore final
{
public:
    explicit DownloadStore(EsentDatabase& database);
    ~DownloadStore();
    DownloadStore(const DownloadStore&) = delete;
    DownloadStore& operator=(const DownloadStore&) = delete;

    std::int32_t Insert(const DownloadRecord& record);

private:
    enum Column : std::size_t { Id, Url, Filename, DestinationPath, Status, TotalBytes,
        DownloadedBytes, DateAdded, DateStarted, DateCompleted, DateModified, ErrorCode, Count };
    JET_SESID session;
    JET_TABLEID table = JET_tableidNil;
    std::array<JET_COLUMNID, Count> columns{};

    void WriteFields(const DownloadRecord& record);
    void SetText(Column column, const std::wstring& value);
    template<class T> void Set(Column column, const T& value);
    template<class T> void SetOptional(Column column, const std::optional<T>& value);
};
}
