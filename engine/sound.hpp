#pragma once
#include <memory>

namespace fly {
struct Airframe;
struct Camera;

// Source range to the head centre, bearing projected onto the listener's
// right axis. Each source supplies both ears, even when its pan is ±1.
struct SoundSource {
    float range{12}, pan{};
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
    float azimuth{}, phase{}; // turns about the hub, clockwise from above the aircraft
    SoundSource port{}, starboard{};
    float jetRear{};
    float portWall{.375f}, starboardWall{.375f}; // metres from the listener
    float clearance{1000}, water{}, volume{1};
};

SoundState soundOf(const Airframe &aircraft, const Camera &listener, bool cockpit, double clearance,
                   bool overWater) noexcept;

// Same synthesizer for a device and deterministic replay. One allocation in
// the constructor. Call render on a single thread, at any block size.
class Sound {
    struct Mix;
    std::unique_ptr<Mix> mix;

  public:
    static constexpr int rate = 48000;
    Sound();
    ~Sound();
    void render(const SoundState &observation, float *interleavedStereo, int frames) noexcept;
};
} // namespace fly
