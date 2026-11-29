#pragma once
#include "DownloadList.h"
#include "../storage/DownloadRecord.h"

DownloadRecord DisplayRecord(const storage::DownloadRecord& record, double rate = 0);
CString TransferRateText(double rate);
