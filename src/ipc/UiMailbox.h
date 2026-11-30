#pragma once
#include <windows.h>
#include <cstdint>

class UiMailbox final
{
public:
    ~UiMailbox();
    bool Open(const wchar_t* name);
    void Arm();
    std::uint32_t Take();
    HANDLE Event() const { return event; }

private:
    HANDLE receiver = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    OVERLAPPED operation{};
    std::uint32_t progress = 0;
    bool pending = false;
};
