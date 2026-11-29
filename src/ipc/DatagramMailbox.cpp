#include "DatagramMailbox.h"
#include <stdexcept>
#include <string>

namespace ipc
{
namespace
{
void Fail(const char* name)
{
    throw std::runtime_error(std::string(name) + ": " + std::to_string(GetLastError()));
}
}

DatagramMailbox::~DatagramMailbox()
{
    if (pending)
    {
        CancelIoEx(receiver, &operation);
        DWORD bytes = 0;
        GetOverlappedResult(receiver, &operation, &bytes, TRUE);
    }
    if (receiver != INVALID_HANDLE_VALUE)
        CloseHandle(receiver);
    if (event)
        CloseHandle(event);
}

void DatagramMailbox::Open(const wchar_t* name)
{
    receiver = CreateMailslotW(name, MaxDatagram, MAILSLOT_WAIT_FOREVER, nullptr);
    if (receiver == INVALID_HANDLE_VALUE)
        Fail("CreateMailslotW");
    event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!event)
        Fail("CreateEventW");
    Arm();
}

void DatagramMailbox::Arm()
{
    ResetEvent(event);
    operation = OVERLAPPED{};
    operation.hEvent = event;
    DWORD bytes = 0;
    if (ReadFile(receiver, buffer.data(), MaxDatagram, &bytes, &operation))
        SetEvent(event);
    else if (GetLastError() != ERROR_IO_PENDING)
        Fail("ReadFile");
    pending = true;
}

Datagram DatagramMailbox::Take()
{
    DWORD bytes = 0;
    if (!GetOverlappedResult(receiver, &operation, &bytes, FALSE))
        Fail("GetOverlappedResult");
    pending = false;
    return Datagram(buffer.begin(), buffer.begin() + bytes);
}

void Send(const wchar_t* name, std::span<const std::byte> bytes)
{
    if (bytes.empty() || bytes.size() > MaxDatagram)
        throw std::runtime_error("Invalid mailslot datagram length");
    HANDLE sender = CreateFileW(name, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (sender == INVALID_HANDLE_VALUE)
        Fail("CreateFileW mailslot");
    DWORD written = 0;
    const BOOL result = WriteFile(sender, bytes.data(), static_cast<DWORD>(bytes.size()),
                                  &written, nullptr);
    const DWORD error = GetLastError();
    CloseHandle(sender);
    if (!result || written != bytes.size())
        throw std::runtime_error("WriteFile mailslot: " + std::to_string(error));
}
}
