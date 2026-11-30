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

std::span<const std::byte> DatagramMailbox::TakeView()
{
    DWORD bytes = 0;
    if (!GetOverlappedResult(receiver, &operation, &bytes, FALSE))
        Fail("GetOverlappedResult");
    pending = false;
    return {buffer.data(), bytes};
}

Datagram DatagramMailbox::Take()
{
    const auto bytes = TakeView();
    return Datagram(bytes.begin(), bytes.end());
}

DatagramSender::DatagramSender(const wchar_t* name)
    : sender(CreateFileW(name, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr))
{
    if (sender == INVALID_HANDLE_VALUE)
        Fail("CreateFileW mailslot");
}

DatagramSender::~DatagramSender()
{
    CloseHandle(sender);
}

void DatagramSender::Write(std::span<const std::byte> bytes) const
{
    DWORD written = 0;
    if (!WriteFile(sender, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr))
        Fail("WriteFile mailslot");
}

void Send(const wchar_t* name, std::span<const std::byte> bytes)
{
    DatagramSender(name).Write(bytes);
}
}
