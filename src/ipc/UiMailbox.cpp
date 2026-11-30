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
    if (!event) return false;
    Arm();
    return true;
}

void UiMailbox::Arm()
{
    ResetEvent(event);
    operation = OVERLAPPED{};
    operation.hEvent = event;
    DWORD bytes = 0;
    ReadFile(receiver, &progress, sizeof(progress), &bytes, &operation);
    pending = true;
}

std::uint32_t UiMailbox::Take()
{
    DWORD bytes = 0;
    GetOverlappedResult(receiver, &operation, &bytes, FALSE);
    pending = false;
    return progress;
}
