#pragma once
#include <afxwin.h>
#include <afxcmn.h>
#include <cstdint>
#include <array>
#include <vector>
#include "CategoryTree.h"

struct DownloadRecord
{
    std::array<CString, 10> cells;
    std::array<std::uint64_t, 5> numeric{};
    Category category = Category::Queued;
    std::int32_t id = 0;
};

class DownloadList final : public CListCtrl
{
public:
    bool CreateTable(CWnd* parent);
    void ApplyProgress(std::uint32_t progress);
    bool HasProgress(std::uint32_t progress) const;
    void SetRecords(std::vector<DownloadRecord> records);
    void SetCatalog(std::vector<DownloadRecord> records);
    void UpdateCatalogRecord(const DownloadRecord& record);
    void SortBy(int column, bool native = false);
    bool Ascending() const { return ascending; }
    int SortColumn() const { return sortColumn; }
    void ToggleColumn(int column);
    void SetCategory(Category value);
    void Refresh();
    int RecordCount() const;
    int ActiveCount() const;

private:
    std::vector<DownloadRecord> records;
    Category category = Category::All;
    int sortColumn = -1;
    bool ascending = true;
    bool catalog = false;
    bool nativeOrder = false;
};
