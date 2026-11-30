#pragma once
#include <afxwin.h>
#include "../storage/DownloadRecord.h"

std::optional<storage::DownloadRecord> CatalogRecordFromUrl(const CString& url);

class AddUrlDialog final : public CDialog
{
public:
    explicit AddUrlDialog(CWnd* parent);
    const storage::DownloadRecord& Record() const { return record; }

protected:
    BOOL OnInitDialog() override;
    void OnOK() override;

private:
    storage::DownloadRecord record;
};
