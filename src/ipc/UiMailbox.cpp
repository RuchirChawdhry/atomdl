#include "UiMailbox.h"

UiMailbox::~UiMailbox()
{
    if (pending)
    {
        CancelIoEx(receiver, &operation);
        DWORD bytes = 0;
        GetOverlappedResult(receiver, &operation, &bytes, TRUE);
    }
    if (receiver != INVALID_HANDLE_VALUE)
        CloseHandle(receiver);
    if (event != nullptr)
        CloseHandle(event);
}

bool UiMailbox::Open(const wchar_t* name)
{
    receiver = CreateMailslotW(name, sizeof(progress), MAILSLOT_WAIT_FOREVER, nullptr);
    if (receiver == INVALID_HANDLE_VALUE)
        return false;

    event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return event != nullptr && Arm();
}

bool UiMailbox::Arm()
{
    ResetEvent(event);
    operation = OVERLAPPED{};
    operation.hEvent = event;
    DWORD bytes = 0;
    if (ReadFile(receiver, &progress, sizeof(progress), &bytes, &operation))
    {
        pending = true;
        SetEvent(event);
        return true;
    }
    pending = GetLastError() == ERROR_IO_PENDING;
    return pending;
}

bool UiMailbox::Take(std::uint32_t& value)
{
    DWORD bytes = 0;
    const BOOL result = GetOverlappedResult(receiver, &operation, &bytes, FALSE);
    pending = !result && GetLastError() == ERROR_IO_INCOMPLETE;
    if (!result || bytes != sizeof(progress))
        return false;

    value = progress;
    return true;
}
