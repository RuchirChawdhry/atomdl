#pragma once
#include <afxwin.h>
#include <afxcmn.h>
#include <cstdint>

class DownloadList final : public CListCtrl
{
public:
    bool CreateTable(CWnd* parent);
    void ApplyProgress(std::uint32_t progress);
    bool HasProgress(std::uint32_t progress) const;

private:
    CImageList icons;
};
