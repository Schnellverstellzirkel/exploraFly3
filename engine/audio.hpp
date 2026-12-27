#pragma once
#include "sound.hpp"
#include <atomic>
#include <cstdint>

namespace fly {
// Exactly one game writer and one audio reader. Each owns a private slot.
// The third slot is in transit. Both exchanges publish the old slot and
// acquire the new one. Only the reader can clear the fresh bit.
class SoundMailbox {
    struct alignas(64) Slot {
        SoundState snapshot;
    } slots[3];

    static constexpr unsigned fresh = 4;
    alignas(64) unsigned writing{0};
    alignas(64) unsigned reading{1};
    alignas(64) std::atomic<unsigned> transit{2};
    static_assert(std::atomic<unsigned>::is_always_lock_free);

  public:
    void publish(const SoundState &state) noexcept {
        slots[writing].snapshot = state;
        writing = transit.exchange(writing | fresh, std::memory_order_acq_rel) & ~fresh;
    }

    // The returned reference stays valid until the consumer calls latest again.
    const SoundState &latest() noexcept {
        if (transit.load(std::memory_order_relaxed) & fresh) {
            reading = transit.exchange(reading, std::memory_order_acq_rel) & ~fresh;
        }
        return slots[reading].snapshot;
    }
};

// Optional SDL2 output. The game can keep running if open() returns false.
// Construct after SDL_Init and destroy before SDL_Quit.
class Audio {
    struct Device;
    std::unique_ptr<Device> device;

  public:
    Audio();
    ~Audio();
    bool open(Powerplant engine = Powerplant::wyvern);
    void update(const SoundState &observation) noexcept;
    uint64_t rendered() const noexcept;
};
} // namespace fly
