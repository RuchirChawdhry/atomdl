#pragma once
#include <windows.h>
#include <optional>
#include <string>

std::optional<std::wstring> SelectDownloadDestination(HWND owner, const std::wstring& filename,
                                                       const std::wstring& existing);
