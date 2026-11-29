#pragma once
#include <windows.h>
#include <filesystem>
#include <string>

class TestDirectory final
{
public:
    explicit TestDirectory(const wchar_t* name)
        : path(std::filesystem::temp_directory_path() /
               (std::wstring(L"AtomDL-") + name + L"-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" +
                std::to_wstring(GetTickCount64())))
    {
        std::filesystem::create_directories(path);
    }

    ~TestDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

    const std::filesystem::path path;
};
