#pragma once
#include <windows.h>
#include <cstddef>
#include <span>
#include <vector>

namespace ipc
{
using Datagram = std::vector<std::byte>;
inline constexpr DWORD MaxDatagram = 256 * 1024;

class DatagramMailbox final
{
public:
    DatagramMailbox() = default;
    ~DatagramMailbox();
    DatagramMailbox(const DatagramMailbox&) = delete;
    DatagramMailbox& operator=(const DatagramMailbox&) = delete;
    void Open(const wchar_t* name);
    void Arm();
    Datagram Take();
    // Borrowed bytes are valid until the next Arm(). Decode before rearming.
    std::span<const std::byte> TakeView();
    HANDLE Event() const { return event; }

private:
    HANDLE receiver = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    OVERLAPPED operation{};
    Datagram buffer = Datagram(MaxDatagram);
    bool pending = false;
};

class DatagramSender final
{
public:
    explicit DatagramSender(const wchar_t* name);
    ~DatagramSender();
    DatagramSender(const DatagramSender&) = delete;
    DatagramSender& operator=(const DatagramSender&) = delete;
    // Local binary datagrams; the caller supplies a nonempty protocol-sized message.
    void Write(std::span<const std::byte> bytes) const;
private:
    HANDLE sender;
};

// One-shot send for endpoints whose lifetime is not controlled by the caller.
void Send(const wchar_t* name, std::span<const std::byte> bytes);
}
