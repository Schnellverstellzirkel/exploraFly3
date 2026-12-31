#pragma once
#include <array>
#include <cstdint>
#include <memory>

namespace fly {
struct Airframe;
struct Camera;

// Source range to the head centre, bearing projected onto the listener's
// right axis. Each source supplies both ears, even when its pan is ±1.
struct SoundSource {
    float range{12}, pan{};
};

// Arrival relative to the direct wave. Zero strength denotes no path.
struct Echo {
    float seconds{}, strength{}, pan{};
};

// One coherent observation. SI units apart from rpm and the load factor in g.
// Zero rpm and zero airspeed represent rest. The control signals are smoothed
// except phase, which only seeds the running propeller when sound starts.
struct SoundState {
    float rpm{}, power{}, speed{}, density{1.225f};
    float induced{}, soundSpeed{340.3f};
    float alpha{}, slip{}, load{}, roll{};
    float separation{}, brake{}, cockpit{};
    float windEast{}, windNorth{}, windUp{};
    float range{16}, pan{}, axial{-1}, wingPan{1};
    float azimuth{}, phase{}; // turns about the hub. Direct drive retains both crank turns.
    SoundSource port{}, starboard{};
    float jetRear{};
    float portWall{.375f}, starboardWall{.375f}; // metres from the listener
    float clearance{1000}, water{}, volume{1};
    float groundSpeed{};
    uint32_t segment{}; // increments on a seek, wrap or respawn
    std::array<float, 3> compression{}; // main left, main right, nose, in metres
    bool glasses{}; // capture with the worn array, independent of camera mount
    std::array<Echo, 3> echoes{}; // beneath the track, port bank, starboard bank
};

SoundState soundOf(const Airframe &aircraft, const Camera &listener, bool cockpit, double clearance,
                   bool overWater) noexcept;

enum class Powerplant { wyvern, traveler };

// Same synthesizer for a device and deterministic replay. One allocation in
// the constructor. Call render on a single thread, at any block size.
class Sound {
    struct Mix;
    std::unique_ptr<Mix> mix;
    Powerplant plant;

  public:
    static constexpr int rate = 48000;
    explicit Sound(Powerplant engine = Powerplant::wyvern);
    ~Sound();
    void render(const SoundState &observation, float *interleavedStereo, int frames) noexcept;
};
} // namespace fly
