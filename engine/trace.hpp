#pragma once
#include "flight.hpp"
#include "head.hpp"
#include "timeline.hpp"
#include "rhythm.hpp"
#include "optics.hpp"
#include "clouds.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace fly {
struct Scene;

// Absolute rig controls at a physics boundary. Pan and tilt are radians.
struct TraceView {
    uint32_t mount{};
    double pan{}, tilt{}, verticalFov{rad(65)}, distance{};
    float rollOffset{}; // Chase rotation about the body forward axis at this tick.
    bool snap{};        // Transfer a paused inspection or explicit cut to the next tick.
    bool pursuit{};     // The worn camera's motor response, independent of playback optics.
};

struct TraceWorld {
    uint32_t region{};
    Light light{orientation(rad(238), rad(25)).forward, 12};
    double density{168};
    Weather weather;
    water::Breeze wind;
    V3 gustOffset{};
    double timeOffset{}, strength{1}, turbulence{1};
    Sensor sensor;
    bool temporal{true};
    double measuredGain{}, measuredShutter{};
    uint32_t route{UINT32_MAX}; // Optional itinerary entry within the region.
    float measuredCompression{};

    static TraceWorld capture(const Scene &scene, uint32_t region, double timeOffset = 0.,
                              Exposure measured = {});
};

struct TraceInput {
    Pilot pilot;
    TraceView view;
    TraceWorld world;
};

struct TraceSample {
    Airframe aircraft;
    TraceInput input;
    int64_t tick{};
    double fraction{};
    bool cut{};
    uint32_t segment{}; // Trace index of most recent cut, including skipped ticks.
    RigStabilizer stabilization;
    HeadMotion head;

    double seconds() const { return double(tick) * Timeline::step + fraction * Timeline::step; }

    // Sets environment and time. The caller selects the map and builds the camera.
    void apply(Scene &scene, bool lockExposure = false) const;
};

// Tick zero is the snapshot in begin(). Push the exact Pilot passed to integrate()
// and the resulting aircraft once per completed tick. Aircraft.wind is the
// authoritative wind sample. All allocations are paid at construction or load.
class Trace {
  public:
    static constexpr uint32_t stride = 120;

    // Reserve virtual storage on a live hotkey. A benchmark can touch each
    // page up front if it will use the full budget.
    explicit Trace(size_t budget = 16u << 20, bool preTouch = false);
    Trace(const Trace &) = delete;
    Trace &operator=(const Trace &) = delete;
    Trace(Trace &&) noexcept = default;
    Trace &operator=(Trace &&) noexcept = default;

    // Recording a turn in progress also needs the camera filter's two internal vectors.
    void begin(const Airframe &start, const TraceInput &input = {}, int64_t simTick = 0,
               RigMemory memory = {}, const HeadMotion *head = nullptr);
    // A cut records an exact replacement after a respawn or map switch.
    // On capacity exhaustion returns false, leaving a playable prefix.
    [[nodiscard]] bool push(const Airframe &after, const TraceInput &input, bool cut = false,
                            int64_t simTick = -1, const HeadMotion *head = nullptr);
    // The camera meters the frame after the latest tick was recorded. Replace
    // just that tick's meter reading. Repeated renders at one tick are safe.
    [[nodiscard]] bool stamp(Exposure measured);

    uint32_t ticks() const { return count_; }

    uint64_t frames(uint32_t numerator = 60, uint32_t denominator = 1) const;
    size_t bytes() const;
    void save(const char *path) const;
    static Trace load(const char *path, size_t maxBytes = 256u << 20);
    // Re-simulate every interval and check hidden state at checkpoints and the end.
    void verify() const;

  private:
    friend class Playback;
    std::unique_ptr<std::byte[]> data_;
    size_t budget_{};

    std::span<const std::byte> stream() const { return {data_.get(), used_}; }

    struct Checkpoint {
        uint32_t offset{}, segment{};
    };

    std::vector<Checkpoint> checkpoints_;
    std::array<std::array<uint64_t, 3>, 46> history_{};
    std::array<uint64_t, 46> lastInput_{};
    decltype(history_) beforeHistory_{};
    decltype(lastInput_) beforeInput_{};
    std::array<uint64_t, 47> lastState_{};
    RigStabilizer stabilization_;
    uint32_t count_{};
    int64_t clock_{};
    uint32_t segment_{};
    size_t used_{};
    size_t lastOffset_{};
    bool full_{}, lastSnapshot_{}, oldGlances_{}, legacyShake_{};
};

// Borrows an immutable trace. Each playback has an independent cursor.
class Playback {
  public:
    explicit Playback(const Trace &trace);
    Playback(Trace &&) = delete;
    // Inclusive range [0, trace.ticks()]. The reference is valid until the next seek.
    const TraceSample &at(uint32_t tick);
    // Frame i is shown at i * denominator / numerator seconds from the beginning.
    // A fractional step is evaluated on a copy and never fed back into the flight.
    TraceSample frame(uint64_t i, uint32_t numerator = 60, uint32_t denominator = 1);

  private:
    const Trace &trace_;
    TraceSample current_;
    std::array<uint64_t, 46> input_{};
    std::array<std::array<uint64_t, 3>, 46> history_{};
    size_t offset_{};
    uint32_t position_{};
    void read(bool restore);
};
} // namespace fly
