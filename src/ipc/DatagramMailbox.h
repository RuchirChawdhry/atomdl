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
    HANDLE Event() const { return event; }

private:
    HANDLE receiver = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    OVERLAPPED operation{};
    Datagram buffer = Datagram(MaxDatagram);
    bool pending = false;
};

void Send(const wchar_t* name, std::span<const std::byte> bytes);
}
