#pragma once
#include "Atom.h"
#include <cstdint>
namespace atoms
{
// Experimental wire format. Participants own references for the entire exchange.
struct Message
{
    ATOM command;
    ATOM component;
    std::uint32_t downloadId;
    std::uint64_t value;
};
static_assert(sizeof(Message) == 16);
}
