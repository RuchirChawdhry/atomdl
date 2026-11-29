#pragma once
#include "DownloadRecord.h"

inline storage::DownloadRecord PersistentSample(int index)
{
    storage::DownloadRecord record;
    record.url = L"https://example.com/\u0928\u092e\u0938\u094d\u0924\u0947/\u8cc7\u6599.zip?i=" + std::to_wstring(index);
    record.filename = L"\u8cc7\u6599-\U0001F680-" + std::to_wstring(index) + L".zip";
    record.destinationPath = L"C:\\Downloads\\" + record.filename;
    record.status = index == 0 ? DownloadStatus::Completed : DownloadStatus::Queued;
    if (index == 0)
    {
        record.totalBytes = 9876543210LL;
        record.downloadedBytes = 9876543210LL;
        record.dateStarted = 134405280010000000LL;
        record.dateCompleted = 134405280020000000LL;
        record.errorCode = 0;
    }
    record.dateAdded = 134405280000000000LL + index;
    record.dateModified = 134405280030000000LL + index;
    if (index == 1)
        record.url += std::wstring(12000, L'x');
    return record;
}
