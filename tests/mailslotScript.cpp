#include <windows.h>
#include <iostream>
#include <string>

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3)
        return 1;

    const bool powershell = std::wstring(argv[1]) == L"powershell";
    const std::wstring name = LR"(\\.\mailslot\AtomDL\Script-)" +
        std::to_wstring(GetCurrentProcessId());
    HANDLE receiver = CreateMailslotW(name.c_str(), 0, 2000, nullptr);
    if (receiver == INVALID_HANDLE_VALUE)
    {
        std::cerr << "CreateMailslotW: " << GetLastError() << '\n';
        return 1;
    }

    std::wstring command = powershell
        ? L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "
        : L"cscript.exe //Nologo ";
    command += L"\"" + std::wstring(argv[2]) + L"\" \"" + name + L"\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                        0, nullptr, nullptr, &startup, &process))
    {
        std::cerr << "CreateProcessW: " << GetLastError() << '\n';
        CloseHandle(receiver);
        return 1;
    }

    const DWORD wait = WaitForSingleObject(process.hProcess, 15000);
    if (wait != WAIT_OBJECT_0)
        TerminateProcess(process.hProcess, 1);
    DWORD exitCode = 1;
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    if (wait != WAIT_OBJECT_0 || exitCode != 0)
    {
        std::cerr << "Script exit: " << exitCode << '\n';
        CloseHandle(receiver);
        return 1;
    }

    DWORD queued = 0;
    GetMailslotInfo(receiver, nullptr, nullptr, &queued, nullptr);
    std::string received;
    DWORD readError = ERROR_SUCCESS;
    for (DWORD index = 0; index < queued; ++index)
    {
        DWORD size = 0;
        GetMailslotInfo(receiver, nullptr, &size, nullptr, nullptr);
        std::string message(size, '\0');
        DWORD bytes = 0;
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        BOOL ok = ReadFile(receiver, message.data(), size, &bytes, &operation);
        if (!ok && GetLastError() == ERROR_IO_PENDING)
            ok = GetOverlappedResult(receiver, &operation, &bytes, TRUE);
        if (!ok)
            readError = GetLastError();
        CloseHandle(operation.hEvent);
        if (!ok)
            break;
        received.append(message.data(), bytes);
    }
    CloseHandle(receiver);

    const std::string expected = powershell ? "AtomDL-PowerShell" : "AtomDL-JScript";
    std::cout << "datagrams=" << queued << " bytes=" << received.size()
              << " payload=" << received << " read_error=" << readError << '\n';
    return received == expected && readError == ERROR_SUCCESS ? 0 : 1;
}
