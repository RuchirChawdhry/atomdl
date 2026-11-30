#include "Transfer.h"
#include <stdexcept>
#include <limits>

namespace transfer
{
Capabilities Describe(Engine engine)
{
    switch (engine)
    {
    case Engine::Bits: return {false, true, false, true};
    case Engine::WinHttp: return {true, false, true, true};
    }
    throw std::invalid_argument("Unknown transfer engine");
}
Response Fetch(Engine engine, const Request& request, const Sink& sink)
{
    if (request.range && (!request.range->length ||
        request.range->offset > (std::numeric_limits<std::uint64_t>::max)() - (request.range->length - 1)))
        throw std::invalid_argument("Invalid byte range");
    switch (engine)
    {
    case Engine::Bits: return FetchBits(request, sink);
    case Engine::WinHttp: return FetchWinHttp(request, sink);
    }
    throw std::invalid_argument("Unknown transfer engine");
}
}
