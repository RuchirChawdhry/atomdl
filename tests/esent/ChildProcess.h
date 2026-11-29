#pragma once
#include <windows.h>
#include <stdexcept>
#include <string>
#include <filesystem>

inline void Require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

class ChildProcess final
{
public:
    ChildProcess(const wchar_t* executable, const std::wstring& arguments)
    {
        std::wstring command = L"\"" + std::wstring(executable) + L"\" " + arguments;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        Require(CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE, 0,
                               nullptr, nullptr, &startup, &process) != FALSE, "CreateProcessW");
        CloseHandle(process.hThread);
    }

    ~ChildProcess()
    {
        if (WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT)
        {
            TerminateProcess(process.hProcess, 99);
            WaitForSingleObject(process.hProcess, 5000);
        }
        CloseHandle(process.hProcess);
    }

    void Wait(DWORD expected = 0)
    {
        Require(WaitForSingleObject(process.hProcess, 30000) == WAIT_OBJECT_0, "Child timeout");
        DWORD code = 0;
        Require(GetExitCodeProcess(process.hProcess, &code) && code == expected, "Child exit code");
    }

    void Kill()
    {
        Require(TerminateProcess(process.hProcess, 99) != FALSE, "TerminateProcess");
        Wait(99);
    }

    HANDLE Handle() const { return process.hProcess; }

private:
    PROCESS_INFORMATION process{};
};
