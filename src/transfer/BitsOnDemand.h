#pragma once
#include "Transfer.h"
#include <memory>

namespace transfer
{
// One native on-demand job; use on its creating MTA thread.
// Only ranges confirmed by BITS are read; holes are never delivered.
class BitsOnDemand final
{
public:
    explicit BitsOnDemand(const Request& request, unsigned notificationIntervalMs = 50);
    ~BitsOnDemand();
    BitsOnDemand(const BitsOnDemand&) = delete;
    BitsOnDemand& operator=(const BitsOnDemand&) = delete;
    std::vector<char> Read(Range range);
    std::vector<Range> Filled() const;
    std::uint64_t NetworkBytes() const;
    unsigned RangeNotifications() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
