#pragma once
#include <cstdint>

namespace ipc
{
// Binary local mailslot notification. The atom-backed window properties
// remain the authoritative state; no property values travel in this message.
struct StateNotice
{
    std::uint64_t window;
    std::uint64_t revision;
    std::uint32_t process;
    std::uint32_t reserved = 0;
};
static_assert(sizeof(StateNotice) == 24);
}
