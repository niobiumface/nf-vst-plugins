#pragma once

#include <atomic>

namespace du
{
inline thread_local int allocDepth = 0;
inline std::atomic<int> allocHits { 0 };

struct AllocGuard
{
    AllocGuard() noexcept { ++allocDepth; }
    ~AllocGuard() { --allocDepth; }
};
} // namespace du
