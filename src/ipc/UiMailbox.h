#pragma once
#include "DatagramMailbox.h"

namespace ipc
{
// One pending ReadFileEx per UI endpoint. Open, consume and close on the
// issuing UI thread, which pumps native APCs through its alertable wait.
class UiMailbox final
{
public:
    UiMailbox() = default;
    ~UiMailbox();
    UiMailbox(const UiMailbox&) = delete;
    UiMailbox& operator=(const UiMailbox&) = delete;
    void Open(const wchar_t* name, DWORD capacity = MaxDatagram);
    void Arm();
    bool Ready() const { return ready; }
    std::span<const std::byte> TakeView();
    void Close();

private:
    static VOID CALLBACK Complete(DWORD status, DWORD bytes, LPOVERLAPPED operation);
    HANDLE receiver = INVALID_HANDLE_VALUE;
    OVERLAPPED operation{};
    Datagram buffer;
    DWORD length = 0;
    bool pending = false;
    bool ready = false;
};
}
