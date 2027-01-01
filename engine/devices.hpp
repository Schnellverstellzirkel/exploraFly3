#pragma once
#include "handling.hpp"
#include "look_packets.hpp"
#include <SDL2/SDL.h>
#include <array>
#include <bitset>

namespace fly {
struct DeviceSettings {
    bool gamepad = true, invertPitch{}, invertLook{}, swapSticks{};
    double inner = .105, outer = .97, expo = .56, mouseDegrees = .1;

    static DeviceSettings environment();
};

struct DeviceActions {
    bool quit{}, fullscreen{}, vsync{}, screenshot{}, pause{}, help{}, performance{}, telemetry{};
    bool glasses{}, hints{};
    bool slower{}, faster{}, step{}, record{}, play{};
    bool reset{}, region{}, camera{}, center{}, forward{}, looking{}, chart{};
    LookPackets::Frame mouse{};
    int mount = -1;               // Direct selection, zero based. -1 leaves the camera unchanged.
    double pan{}, tilt{}, zoom{}; // Radians right/up and wheel steps inward.
};

// Main thread, after Host::open and before Host destruction. The caller pumps SDL
// and forwards each event to both Host and Devices. No window ownership.
class Devices {
  public:
    explicit Devices(SDL_Window *window, DeviceSettings settings = DeviceSettings::environment());
    Devices(const Devices &) = delete;
    Devices &operator=(const Devices &) = delete;
    ~Devices();

    void handle(const SDL_Event &event);
    // All live cameras share one latch. Replays own their recorded view.
    void liveView(bool enabled);

    // Drain UI edges and camera motion once after polling, including paused frames.
    DeviceActions frame(double wallSeconds, bool active) {
        // Only unscheduled transitions need a reading of SDL's clock.
        return frame(wallSeconds, active,
                     (count > assigned || !packets.empty()) ? SDL_GetTicks() : 0);
    }

    DeviceActions frame(double wallSeconds, bool active, Uint32 wallMs);
    // Call before Timeline::advance with the same arguments. Sample once per tick.
    void prepare(const Timeline &timeline, int64_t elapsedNs, Timeline::Speed speed);
    // Position integrates the exploration throttle here. With rate, the
    // airframe owns its lever, so a released hand contributes exactly zero.
    enum class Throttle { position, rate };
    Pilot sample(Throttle mode = Throttle::position);
    void reset();
    bool assisted() const;

    SDL_JoystickID controller() const { return padId; }

    uint64_t overruns() const { return dropped; }

  private:
    // Six canonical SDL axes, packed key and gamepad states. Same-ms events
    // share one snapshot, with a separate mask for taps too quick to resolve.
    struct State {
        std::array<Sint16, SDL_CONTROLLER_AXIS_MAX> axes{};
        uint32_t buttons{};
    };

    struct Change {
        int64_t time; // SDL milliseconds, then converted to Timeline remainder units.
        State state;
        uint32_t pressed;
    };

    DeviceSettings profile;
    DeviceActions actions;
    LookPackets packets;
    Handling handling;
    State live, current;
    V3 padInput{}, look{};
    double boost{};
    Uint32 windowId{}, lastMs{};
    int64_t phase{}, cursor{};
    std::bitset<SDL_NUM_SCANCODES> keys;
    bool focused{}, entering{}, freeLook{}, captureRequested{}, captured{}, liveCamera{true};

    SDL_GameController *pad{};
    SDL_JoystickID padId = -1;
    std::array<Sint16, SDL_CONTROLLER_AXIS_MAX> raw{};
    std::bitset<SDL_CONTROLLER_BUTTON_MAX> padButtons;
    unsigned blocked{};
    bool controllers{}, syncPad{};

    // 100 ms maximum accepted frame plus up to 16.67 ms of a quarter-speed tick.
    static constexpr unsigned capacity = 128;
    unsigned first{}, assigned{}, count{};
    uint64_t dropped{};
    std::array<Change, capacity> changes;

    void focus(bool active);
    void release();
    void capture(bool enabled);
    void key(const SDL_KeyboardEvent &event);
    void connect(int index);
    void discover();
    void disconnect();
    void disarmPad();
    void readPad();
    void button(const SDL_ControllerButtonEvent &event);
    void axis(Uint8 index, Sint16 value, Uint32 stamp);
    V3 deflection(const State &state, bool camera) const;
    void queue(Uint32 stamp, uint32_t pressed = 0);
    void apply(const State &state);
    void settle();
    int64_t age(int64_t stamp, int64_t span) const;
};
} // namespace fly
