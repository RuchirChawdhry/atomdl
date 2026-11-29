#include "CatalogDisplay.h"

namespace
{
CString Bytes(std::int64_t value)
{
    const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB"};
    double number = static_cast<double>(value);
    int unit = 0;
    while (number >= 1000 && unit < 5)
    {
        number /= 1000;
        ++unit;
    }
    CString text;
    if (unit == 0)
        text.Format(L"%lld B", static_cast<long long>(value));
    else
        text.Format(L"%.2f %s", number, units[unit]);
    return text;
}

CString Date(std::int64_t timestamp)
{
    ULARGE_INTEGER value{};
    value.QuadPart = static_cast<ULONGLONG>(timestamp);
    FILETIME utc{value.LowPart, value.HighPart};
    SYSTEMTIME system{}, local{};
    if (!FileTimeToSystemTime(&utc, &system) ||
        !SystemTimeToTzSpecificLocalTime(nullptr, &system, &local))
        return L"--";
    CString text;
    text.Format(L"%04u-%02u-%02u %02u:%02u", static_cast<unsigned>(local.wYear),
        static_cast<unsigned>(local.wMonth), static_cast<unsigned>(local.wDay),
        static_cast<unsigned>(local.wHour), static_cast<unsigned>(local.wMinute));
    return text;
}
}

DownloadRecord DisplayRecord(const storage::DownloadRecord& record)
{
    DownloadRecord display;
    display.id = record.id;
    display.category = static_cast<Category>(record.status);
    display.cells[0] = record.filename.c_str();
    display.cells[1] = record.totalBytes ? Bytes(*record.totalBytes) : CString(L"--");
    display.cells[2] = Bytes(record.downloadedBytes);
    display.cells[3] = L"--";
    if (record.totalBytes && *record.totalBytes > 0)
    {
        const double percent = 100.0 * static_cast<double>(record.downloadedBytes) /
            static_cast<double>(*record.totalBytes);
        display.cells[3].Format(L"%.0f%%", percent);
        display.numeric[2] = static_cast<std::uint64_t>(percent);
    }
    display.cells[4] = L"--";
    display.cells[5] = L"--";
    const wchar_t* statuses[] = {L"", L"Queued", L"Downloading", L"Paused",
        L"Completed", L"Failed", L"Cancelled"};
    display.cells[6] = statuses[static_cast<unsigned>(record.status)];
    display.cells[7] = Date(record.dateAdded);
    display.cells[8] = record.url.c_str();
    display.numeric[0] = static_cast<std::uint64_t>(record.totalBytes.value_or(0));
    display.numeric[1] = static_cast<std::uint64_t>(record.downloadedBytes);
    return display;
}
