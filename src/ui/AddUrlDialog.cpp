#include "AddUrlDialog.h"
#include "../../resources/resource.h"
#include <winhttp.h>
#include <utility>

std::optional<storage::DownloadRecord> CatalogRecordFromUrl(const CString& input)
{
    CString url(input);
    url.Trim();
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (url.IsEmpty() ||
        !WinHttpCrackUrl(url.GetString(), static_cast<DWORD>(url.GetLength()), 0, &parts) ||
        (parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS) ||
        parts.dwHostNameLength == 0)
        return std::nullopt;

    storage::DownloadRecord record;
    record.url = url.GetString();
    if (parts.dwUrlPathLength != 0)
    {
        const std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        record.filename = path.substr(path.find_last_of(L'/') + 1);
    }
    if (record.filename.empty())
        record.filename.assign(parts.lpszHostName, parts.dwHostNameLength);

    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER timestamp{};
    timestamp.LowPart = now.dwLowDateTime;
    timestamp.HighPart = now.dwHighDateTime;
    record.dateAdded = static_cast<std::int64_t>(timestamp.QuadPart);
    record.dateModified = record.dateAdded;
    return record;
}

AddUrlDialog::AddUrlDialog(CWnd* parent) : CDialog(IDD_ADD_URL, parent) {}

BOOL AddUrlDialog::OnInitDialog()
{
    CDialog::OnInitDialog();
    SendDlgItemMessage(IDC_TRANSFER_ENGINE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"BITS"));
    SendDlgItemMessage(IDC_TRANSFER_ENGINE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WinHTTP"));
    SendDlgItemMessage(IDC_TRANSFER_ENGINE, CB_SETCURSEL, 0, 0);
    SetDlgItemInt(IDC_TRANSFER_SEGMENTS, 1, FALSE);
    SetDlgItemInt(IDC_TRANSFER_RATE, 0, FALSE);
    return TRUE;
}

void AddUrlDialog::OnOK()
{
    CString url;
    GetDlgItemText(IDC_URL_EDIT, url);
    const std::optional<storage::DownloadRecord> parsed = CatalogRecordFromUrl(url);
    if (!parsed)
    {
        AfxMessageBox(L"Enter a valid HTTP or HTTPS URL.", MB_OK | MB_ICONINFORMATION);
        return;
    }
    record = *parsed;
    record.engine = SendDlgItemMessage(IDC_TRANSFER_ENGINE, CB_GETCURSEL) == 1 ?
        transfer::Engine::WinHttp : transfer::Engine::Bits;
    if (record.engine == transfer::Engine::WinHttp)
    {
        BOOL validSegments = FALSE, validRate = FALSE;
        const UINT segments = GetDlgItemInt(IDC_TRANSFER_SEGMENTS, &validSegments, FALSE);
        const UINT rate = GetDlgItemInt(IDC_TRANSFER_RATE, &validRate, FALSE);
        if (!validSegments || segments < 1 || segments > 16 || !validRate)
        {
            AfxMessageBox(L"Enter 1-16 segments and a nonnegative bandwidth cap.");
            return;
        }
        record.winHttpSegments = static_cast<std::uint8_t>(segments);
        record.winHttpBytesPerSecond = static_cast<std::int64_t>(rate) * 1024;
    }
    CDialog::OnOK();
}
