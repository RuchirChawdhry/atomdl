#include "DatabasePaths.h"
#include <windows.h>
#include <shlobj.h>
#include <stdexcept>

std::filesystem::path DatabasePaths::ApplicationRoot()
{
    PWSTR value = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &value);
    if (FAILED(result))
        throw std::runtime_error("SHGetKnownFolderPath: " + std::to_string(result));
    const std::filesystem::path root = std::filesystem::path(value) / L"AtomDL" / L"database";
    CoTaskMemFree(value);
    return root;
}

DatabasePaths DatabasePaths::Create(const std::filesystem::path& root)
{
    const std::filesystem::path absolute = std::filesystem::absolute(root);
    DatabasePaths paths{absolute, absolute / L"AtomDL.edb", absolute / L"logs", absolute / L"system"};
    std::filesystem::create_directories(paths.logs);
    std::filesystem::create_directories(paths.system);
    return paths;
}
