// All queue owners share GSP callback slots. Borrowed packet writers do not claim the device.
#pragma once
#include <atomic>

namespace citrogx::detail {

enum class Owner : unsigned { Idle, Scene, HD, Raster, Canvas, DS };
inline std::atomic<Owner> queueOwner{Owner::Idle};

// Acquire before changing callbacks or using the global GPUCMD buffer. A second start
// must not invalidate an active session, even when it requests the same backend.
inline bool acquire(Owner owner) noexcept {
    auto expected = Owner::Idle;
    return queueOwner.compare_exchange_strong(expected, owner);
}

// A shutdown with no matching start cannot release somebody else's callbacks.
// Keep the claim on a stalled GPU until the process exits.
inline void release(Owner owner) noexcept {
    queueOwner.compare_exchange_strong(owner, Owner::Idle);
}

} // namespace citrogx::detail
