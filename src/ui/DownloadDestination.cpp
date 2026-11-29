#include "DownloadDestination.h"
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <filesystem>
#include <stdexcept>

namespace
{
void Check(HRESULT result)
{
    if (FAILED(result))
        throw std::runtime_error("Destination dialog HRESULT " + std::to_string(result));
}
struct Apartment
{
    Apartment() { Check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)); }
    ~Apartment() { CoUninitialize(); }
};
}
std::optional<std::wstring> SelectDownloadDestination(HWND owner, const std::wstring& filename,
                                                       const std::wstring& existing)
{
    Apartment apartment;
    Microsoft::WRL::ComPtr<IFileSaveDialog> dialog;
    Check(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(dialog.GetAddressOf())));
    FILEOPENDIALOGOPTIONS options{};
    Check(dialog->GetOptions(&options));
    Check(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR));
    Check(dialog->SetTitle(L"Choose download destination"));
    PWSTR folder = nullptr;
    std::wstring initial;
    if (!existing.empty()) initial = std::filesystem::path(existing).parent_path().wstring();
    else
    {
        Check(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &folder));
        initial = folder;
        CoTaskMemFree(folder);
    }
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(), nullptr, IID_PPV_ARGS(item.GetAddressOf()))))
        Check(dialog->SetFolder(item.Get()));
    const std::wstring leaf = existing.empty() ? filename : std::filesystem::path(existing).filename().wstring();
    Check(dialog->SetFileName(leaf.c_str()));
    const HRESULT result = dialog->Show(owner);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    Check(result);
    item.Reset();
    Check(dialog->GetResult(item.GetAddressOf()));
    PWSTR path = nullptr;
    Check(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
    const std::wstring destination(path);
    CoTaskMemFree(path);
    return destination;
}
