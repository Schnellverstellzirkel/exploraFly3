#include "devices.hpp"
#include "devicesHelp.hpp"
#include "flight.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string_view>

using namespace fly;
using Speed = Timeline::Speed;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        std::fprintf(stderr, "Devices failed · %s (SDL: %s)\n", why, SDL_GetError());
        std::exit(1);
    }
}

bool near(double a, double b) {
    return std::abs(a - b) < 1.e-12;
}

void key(Devices &input, SDL_Scancode code, bool down, Uint32 stamp = 0, bool repeat = false,
         Uint16 modifiers = 0, Uint32 window = 0) {
    SDL_Event e{};
    e.key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.timestamp = stamp;
    e.key.repeat = repeat;
    e.key.keysym.scancode = code;
    e.key.keysym.mod = modifiers;
    e.key.windowID = window;
    input.handle(e);
}

void windowEvent(Devices &input, Uint8 event, Uint32 id = 0) {
    SDL_Event e{};
    e.window.type = SDL_WINDOWEVENT;
    e.window.windowID = id;
    e.window.event = event;
    input.handle(e);
}

void shortcuts() {
    Devices input(nullptr, {.gamepad = false});
    for (auto [label, action] : deviceHelp) {
        require(label.size() <= 12 && action.size() <= 18, "Help labels fit");
    }
    constexpr std::pair<SDL_Scancode, bool DeviceActions::*> bindings[] = {
        {SDL_SCANCODE_ESCAPE, &DeviceActions::quit},
        {SDL_SCANCODE_F11, &DeviceActions::fullscreen},
        {SDL_SCANCODE_V, &DeviceActions::vsync},
        {SDL_SCANCODE_F5, &DeviceActions::screenshot},
        {SDL_SCANCODE_P, &DeviceActions::pause},
        {SDL_SCANCODE_F1, &DeviceActions::help},
        {SDL_SCANCODE_F2, &DeviceActions::performance},
        {SDL_SCANCODE_F3, &DeviceActions::telemetry},
        {SDL_SCANCODE_F4, &DeviceActions::glasses},
        {SDL_SCANCODE_F8, &DeviceActions::hints},
        {SDL_SCANCODE_F6, &DeviceActions::record},
        {SDL_SCANCODE_F7, &DeviceActions::play},
        {SDL_SCANCODE_LEFTBRACKET, &DeviceActions::slower},
        {SDL_SCANCODE_RIGHTBRACKET, &DeviceActions::faster},
        {SDL_SCANCODE_PERIOD, &DeviceActions::step},
        {SDL_SCANCODE_R, &DeviceActions::reset},
        {SDL_SCANCODE_TAB, &DeviceActions::region},
        {SDL_SCANCODE_C, &DeviceActions::camera}};
    for (auto [code, action] : bindings) {
        key(input, code, true);
        require(input.frame(.01, true).*action, "Shortcut edge missing");
        key(input, code, true, 0, true);
        key(input, code, true);
        key(input, code, false);
        require(!(input.frame(.01, true).*action), "Shortcut repeated");
    }
    key(input, SDL_SCANCODE_N, true);
    require(input.frame(.01, true).chart && input.frame(.01, true).chart,
            "Chart glance must stay active while held");
    key(input, SDL_SCANCODE_N, false);
    require(!input.frame(.01, true).chart, "Chart glance stuck after key release");
    for (int i = 0; i < 6; ++i) {
        for (auto start : {SDL_SCANCODE_1, SDL_SCANCODE_KP_1}) {
            key(input, SDL_Scancode(start + i), true);
            require(input.frame(.01, true).mount == i, "Direct mount index");
            require(input.frame(.01, true).mount == -1, "Mount repeats");
        }
    }
    key(input, SDL_SCANCODE_TAB, true, 0, false, KMOD_ALT);
    key(input, SDL_SCANCODE_P, true, 0, false, 0, 123);
    windowEvent(input, SDL_WINDOWEVENT_CLOSE, 123);
    auto edges = input.frame(.01, true);
    require(!edges.region && !edges.pause && !edges.quit, "Foreign event or Alt+Tab");
    windowEvent(input, SDL_WINDOWEVENT_CLOSE);
    require(input.frame(.01, false).quit, "Close while unfocused");
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    input.handle(quit);
    require(input.frame(.01, false).quit, "Global quit");
}

void controls() {
    Devices input(nullptr, {.gamepad = false});
    key(input, SDL_SCANCODE_S, true);
    key(input, SDL_SCANCODE_A, true);
    key(input, SDL_SCANCODE_Q, true);
    auto p = input.sample();
    require(p.pitch > 0 && p.pitch < 1 && p.roll < 0 && p.yaw < 0 && input.assisted(),
            "Default pressure shaping and signs");
    key(input, SDL_SCANCODE_H, true);
    key(input, SDL_SCANCODE_H, false);
    key(input, SDL_SCANCODE_SPACE, true);
    key(input, SDL_SCANCODE_L, true);
    p = input.sample();
    require(p.pitch == 1 && p.roll == -1 && p.yaw == -1 && p.brake == 1 && p.level,
            "Direct simultaneous axes");
    key(input, SDL_SCANCODE_W, true);
    key(input, SDL_SCANCODE_D, true);
    key(input, SDL_SCANCODE_E, true);
    p = input.sample();
    require(p.pitch == 0 && p.roll == 0 && p.yaw == 0, "Opposed axes cancel");
    input.reset();
    require(!input.assisted(), "Preference survives reset");
    key(input, SDL_SCANCODE_UP, true);
    require(input.sample().pitch == -1, "Forward arrow lowers nose");
    key(input, SDL_SCANCODE_W, true);
    key(input, SDL_SCANCODE_UP, false);
    require(input.sample().pitch == -1, "Forward key remains down after arrow release");
    key(input, SDL_SCANCODE_DOWN, true);
    require(input.sample().pitch == 0, "Opposite keyboard and arrow cancel");
    key(input, SDL_SCANCODE_W, false);
    require(input.sample().pitch == 1, "Back arrow lifts nose");
    input.reset();
    key(input, SDL_SCANCODE_LSHIFT, true);
    key(input, SDL_SCANCODE_RSHIFT, true);
    key(input, SDL_SCANCODE_LSHIFT, false);
    p = input.sample();
    require(p.surge && !p.boost && p.agile, "Shift accelerates independently of throttle");
    key(input, SDL_SCANCODE_RSHIFT, false);
    require(!input.sample().surge, "Releasing the last Shift ends boost");
    key(input, SDL_SCANCODE_PAGEUP, true);
    for (int i = 0; i < 300; ++i) {
        p = input.sample();
    }
    require(near(p.boost, .5) && !p.surge, "Manual throttle only");
    key(input, SDL_SCANCODE_RCTRL, true);
    require(input.sample().boost == p.boost, "Opposed throttle");
    key(input, SDL_SCANCODE_PAGEUP, false);
    require(input.sample().boost < p.boost, "Ctrl reduces throttle");
    key(input, SDL_SCANCODE_RCTRL, false);
    key(input, SDL_SCANCODE_G, true);
    p = input.sample();
    require(!p.cruise && p.boost == 0, "Glide closes throttle");
    key(input, SDL_SCANCODE_G, false);
    key(input, SDL_SCANCODE_G, true);
    require(input.sample().cruise, "Return to cruise");
    key(input, SDL_SCANCODE_W, true);
    key(input, SDL_SCANCODE_D, true);
    key(input, SDL_SCANCODE_E, true);
    key(input, SDL_SCANCODE_LSHIFT, true);
    windowEvent(input, SDL_WINDOWEVENT_FOCUS_LOST);
    key(input, SDL_SCANCODE_R, true);
    p = input.sample();
    require(!p.roll && !p.yaw && !p.pitch && !p.boost && !p.surge, "Neutral on blur");
    windowEvent(input, SDL_WINDOWEVENT_FOCUS_GAINED);
    key(input, SDL_SCANCODE_D, true, 0, true);
    key(input, SDL_SCANCODE_RSHIFT, true);
    require(!input.frame(.01, true).reset, "Action ignored in background");
    p = input.sample();
    require(p.roll == 0 && p.boost == 0 && !p.surge,
            "Held key or Wayland modifier ignored after refocus");
    key(input, SDL_SCANCODE_RSHIFT, false);
    key(input, SDL_SCANCODE_D, true);
    input.frame(.01, false);
    input.frame(.01, true);
    require(input.sample().roll == 0, "Host focus fallback clears input");
}

constexpr int64_t ms = 1'000'000;
constexpr Uint32 start = UINT32_MAX - 100;

struct Press {
    int when;
    SDL_Scancode key;
    bool down;
};

constexpr Press script[] = {{0, SDL_SCANCODE_H, true},         {0, SDL_SCANCODE_H, false},
                            {3, SDL_SCANCODE_PAGEUP, true},    {7, SDL_SCANCODE_S, true},
                            {13, SDL_SCANCODE_A, true},        {14, SDL_SCANCODE_A, false},
                            {17, SDL_SCANCODE_Q, true},        {26, SDL_SCANCODE_W, true},
                            {37, SDL_SCANCODE_Q, false},       {41, SDL_SCANCODE_L, true},
                            {50, SDL_SCANCODE_W, false},       {63, SDL_SCANCODE_L, false},
                            {65, SDL_SCANCODE_S, false},       {88, SDL_SCANCODE_SPACE, true},
                            {107, SDL_SCANCODE_SPACE, false},  {192, SDL_SCANCODE_D, true},
                            {192, SDL_SCANCODE_D, false},      {255, SDL_SCANCODE_E, true},
                            {273, SDL_SCANCODE_LSHIFT, true},  {464, SDL_SCANCODE_E, false},
                            {557, SDL_SCANCODE_LSHIFT, false}, {603, SDL_SCANCODE_PAGEUP, false},
                            {663, SDL_SCANCODE_LCTRL, true},   {863, SDL_SCANCODE_LCTRL, false},
                            {895, SDL_SCANCODE_H, true},       {948, SDL_SCANCODE_H, false},
                            {1012, SDL_SCANCODE_W, true},      {1131, SDL_SCANCODE_D, true},
                            {1201, SDL_SCANCODE_W, false},     {1308, SDL_SCANCODE_D, false}};

struct Run {
    std::array<Pilot, 960> pilots;
    int count{};
    Airframe plane = launch({0, 0, 1500}, .12);
};

Run simulate(int fps, Speed speed, Devices::Throttle mode = Devices::Throttle::position) {
    Devices input(nullptr, {.gamepad = false});
    Timeline t;
    Run run;
    size_t i = 0;
    int64_t now = 0;
    constexpr int64_t end = 2'000'000'000;
    for (int frame = 1; now < end; ++frame) {
        int64_t next = std::min(end, int64_t(frame) * 1'000'000'000 / fps);
        int64_t elapsed = next - now;
        while (i < std::size(script) && script[i].when * ms <= next) {
            const auto &event = script[i++];
            key(input, event.key, event.down, start + event.when);
        }
        input.frame(elapsed * 1.e-9, true, start + Uint32(next / ms));
        input.prepare(t, elapsed, speed);
        t.advance(elapsed, speed, [&](int64_t tick) {
            require(tick == run.count && run.count < int(run.pilots.size()), "Tick order");
            Pilot p = input.sample(mode);
            run.pilots[run.count++] = p;
            integrate(run.plane, p, {}, Timeline::step);
        });
        now = next;
    }
    require(!input.overruns(), "Unexpected timeline overflow");
    return run;
}

void movingLever() {
    // Page Up and Shift overlap. They drive one lever, and neither
    // releasing it nor a 1 ms frame can teleport the aircraft to idle.
    constexpr auto rate = Devices::Throttle::rate;
    for (auto speed : {Speed::quarter, Speed::half, Speed::normal, Speed::twice}) {
        auto ref = simulate(1000, speed, rate);
        double total = 0.;
        for (int i = 0; i < ref.count; ++i) {
            total += ref.pilots[i].boost;
        }
        require(near(total, .400 * Timeline::hz * int(speed) / 4.), "Signed lever duration");
        for (int fps : {23, 60, 257}) {
            auto split = simulate(fps, speed, rate);
            require(split.count == ref.count, "Lever ticks");
            for (int i = 0; i < ref.count; ++i) {
                require(near(split.pilots[i].boost, ref.pilots[i].boost), "Lever duty");
            }
        }
    }
    Devices input(nullptr, {.gamepad = false});
    key(input, SDL_SCANCODE_LSHIFT, true);
    require(input.sample(rate).boost == 1., "Power up");
    key(input, SDL_SCANCODE_LCTRL, true);
    require(input.sample(rate).boost == 0., "Two hands oppose");
    key(input, SDL_SCANCODE_LSHIFT, false);
    auto close = input.sample(rate);
    require(close.boost == -1. && !close.brake, "Reduce power without braking");
    key(input, SDL_SCANCODE_LCTRL, false);
    require(input.sample(rate).boost == 0., "Release without latching");
}

void timeline() {
    int64_t compared = 0;
    for (auto speed : {Speed::quarter, Speed::half, Speed::normal, Speed::twice}) {
        auto ref = simulate(1000, speed);
        double pitch = 0, roll = 0, brake = 0;
        for (int i = 0; i < ref.count / 2; ++i) {
            const auto &p = ref.pilots[i];
            pitch += p.pitch;
            roll += p.roll;
            brake += p.brake;
        }
        double rate = Timeline::hz * int(speed) / 4.;
        require(near(pitch, .034 * rate), "Pitch integral including overlap");
        require(near(roll, 1 - .001 * rate), "Sub-tick roll plus simultaneous tap");
        require(near(brake, .019 * rate), "Brake integral across SDL timestamp wrap");
        require(near(ref.pilots[ref.count - 1].boost, .16 * int(speed) / 4.), "Throttle integral");
        for (int fps : {10, 15, 24, 30, 50, 59, 60, 90, 120, 144, 165, 240, 360, 480, 720, 997}) {
            auto result = simulate(fps, speed);
            require(result.count == ref.count, "Frame rate changed tick count");
            for (int i = 0; i < ref.count; ++i) {
                const auto &a = ref.pilots[i];
                const auto &b = result.pilots[i];
                require(a.pitch == b.pitch && a.roll == b.roll && a.yaw == b.yaw &&
                            a.boost == b.boost && a.brake == b.brake && a.level == b.level &&
                            a.cruise == b.cruise && a.surge == b.surge && a.agile == b.agile,
                        "Frame rate changed pilot");
                ++compared;
            }
            require(norm2(ref.plane.location - result.plane.location) == 0 &&
                        norm2(ref.plane.velocity - result.plane.velocity) == 0,
                    "Frame rate changed trajectory");
        }
    }
    std::printf(
        "Devices · %ld pilot ticks equal at 10–1000 FPS × 4 speeds · identical trajectories\n",
        long(compared));
}

void pauses() {
    Devices input(nullptr, {.gamepad = false});
    Timeline t;
    key(input, SDL_SCANCODE_H, true);
    key(input, SDL_SCANCODE_S, true, 1);
    input.frame(.002, true, 2);
    input.prepare(t, 2 * ms, Speed::normal);
    t.advance(2 * ms, Speed::normal, [](auto) { require(false, "Extra tick"); });
    key(input, SDL_SCANCODE_S, false, 3);
    input.frame(.002, true, 4);
    input.prepare(t, 2 * ms, Speed::twice);
    t.advance(2 * ms, Speed::twice, [&](auto) {
        require(near(input.sample().pitch, .72), "Speed switch inside one partial tick");
    });
    require(t.tick == 1, "Double-speed step");
    key(input, SDL_SCANCODE_S, true, 7);
    key(input, SDL_SCANCODE_S, false, 10);
    key(input, SDL_SCANCODE_SPACE, true, 12);
    input.frame(.009, true, 13);
    input.prepare(t, 9 * ms, Speed::paused);
    auto step = input.sample();
    require(step.pitch == 0 && step.brake == 1, "Pause settles to live held state");
    input.reset();
    for (int i = 0; i < 2048; ++i) {
        key(input, SDL_SCANCODE_A, !(i & 1), i);
    }
    input.frame(2.048, true, 2048);
    input.prepare(t, 2048 * ms, Speed::normal);
    t.advance(2048 * ms, Speed::normal, [&](auto) { input.sample(); });
    input.frame(.01, true, 2058);
    input.prepare(t, 10 * ms, Speed::normal);
    Pilot last{};
    t.advance(10 * ms, Speed::normal, [&](auto) { last = input.sample(); });
    require(input.overruns() && !last.roll && t.lost > 0, "Overflow recovers to released state");
}

void dense() {
    Devices input(nullptr, {.gamepad = false});
    key(input, SDL_SCANCODE_H, true);
    Timeline t;
    double area = 0;
    for (int frame = 0; frame < 20; ++frame) {
        for (int i = 1; i <= 100; ++i) {
            key(input, SDL_SCANCODE_S, i % 2, frame * 100 + i);
        }
        input.frame(.1, true, (frame + 1) * 100);
        input.prepare(t, 100 * ms, Speed::quarter);
        t.advance(100 * ms, Speed::quarter, [&](auto) { area += input.sample().pitch; });
    }
    require(!input.overruns() && near(area, 60), "Dense 1 kHz changes with a carry tick");
}

// Feed the same millisecond mouse stream in different display batches.
// Cross timestamp wrap, unfinished ticks and many changes of direction.
void sweeps() {
    double worst = 0., coarse = 0.;
    unsigned ticks = 0;
    for (bool grouped : {false, true}) {
        for (auto speed : {Speed::quarter, Speed::half, Speed::normal, Speed::twice}) {
            for (int fps : {10, 25, 30, 50, 60, 90, 120, 144, 240, 480, 1000}) {
                Devices input(nullptr, {.gamepad = false});
                SDL_Event e{};
                e.button.type = SDL_MOUSEBUTTONDOWN;
                e.button.button = SDL_BUTTON_RIGHT;
                input.handle(e);
                Timeline time;
                int packet = 1, seen = 1;
                double pan = 0., tilt = 0., x = 0., y = 0.;
                auto right = [&](int i) { return grouped ? 2 : (i / 47) % 2 ? 2 : -2; };
                auto up = [&](int i) { return grouped ? 1 : (i / 83) % 2 ? 1 : -1; };
                int64_t now = 0;
                for (int frame = 1; frame <= fps; ++frame) {
                    int64_t end = int64_t(frame) * 1'000'000'000 / fps;
                    int64_t dt = end - now;
                    Uint32 stamp = start + Uint32(end / ms);
                    for (; packet * ms <= end; ++packet) {
                        e = {};
                        e.motion.type = SDL_MOUSEMOTION;
                        e.motion.timestamp = grouped ? stamp : start + packet;
                        e.motion.xrel = right(packet);
                        e.motion.yrel = -up(packet);
                        input.handle(e);
                    }
                    auto a = input.frame(dt * 1.e-9, true, stamp);
                    LookPackets::Path sweep(a.mouse, time, dt, speed);
                    double framePan = pan, frameTilt = tilt;
                    time.advance(dt, speed, [&](int64_t tick) {
                        auto d = sweep.tick();
                        pan += d.x;
                        tilt += d.y;
                        while (seen * ms * Timeline::hz * int(speed) <=
                               (tick + 1) * Timeline::denominator) {
                            x += right(seen);
                            y += up(seen);
                            ++seen;
                        }
                        double error =
                            std::max(std::abs(deg(pan) - .1 * x), std::abs(deg(tilt) - .1 * y));
                        (grouped ? coarse : worst) = std::max(grouped ? coarse : worst, error);
                        ++ticks;
                    });
                    pan += a.pan - sweep.used.x;
                    tilt += a.tilt - sweep.used.y;
                    require(std::abs(pan - framePan - a.pan) < 1e-12 &&
                                std::abs(tilt - frameTilt - a.tilt) < 1e-12,
                            "Lost relative motion");
                    now = end;
                }
            }
        }
    }
    printf("Mouse · %u ticks · timestamp error %.9f° · poll batches %.6f°\n", ticks, worst, coarse);
    require(worst < 1e-8 && coarse < .201, "Mouse path depends on display cadence");
}

void mouse() {
    Devices input(nullptr, {.gamepad = false});
    SDL_Event e{};
    auto button = [&](Uint8 code, bool down) {
        e = {};
        e.button.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.button = code;
        input.handle(e);
    };
    auto move = [&](int x, int y) {
        e = {};
        e.motion.type = SDL_MOUSEMOTION;
        e.motion.xrel = x;
        e.motion.yrel = y;
        input.handle(e);
    };
    move(1000, -1000);
    button(SDL_BUTTON_RIGHT, true);
    move(31, -42);
    button(SDL_BUTTON_RIGHT, false);
    move(-1, 2);
    e = {};
    e.wheel.type = SDL_MOUSEWHEEL;
    e.wheel.y = 1;
    e.wheel.preciseY = .25;
    input.handle(e);
    e.wheel.preciseY = 0;
    e.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    input.handle(e);
    e.wheel.preciseY = std::numeric_limits<float>::quiet_NaN();
    input.handle(e);
    auto a = input.frame(.1, true);
    require(near(a.pan, rad(3)) && near(a.tilt, rad(4)) && a.looking, "Raw mouse distance");
    require(a.zoom == -.75, "Fractional wheel, flip, invalid event");
    button(SDL_BUTTON_MIDDLE, true);
    a = input.frame(.001, true);
    require(a.center && !a.looking && !a.pan && !a.tilt && !a.zoom, "Mouse edges drain");
    button(SDL_BUTTON_RIGHT, true);
    move(22, 32);
    windowEvent(input, SDL_WINDOWEVENT_FOCUS_LOST);
    windowEvent(input, SDL_WINDOWEVENT_FOCUS_GAINED);
    move(20, 32);
    a = input.frame(.01, true);
    require(!a.looking && !a.tilt && !a.pan, "Blur releases drag");
    input.liveView(true);
    button(SDL_BUTTON_RIGHT, true);
    button(SDL_BUTTON_RIGHT, false);
    require(input.frame(.001, true).looking, "Free look remains on after release");
    move(7, -13);
    a = input.frame(.001, true);
    require(near(a.pan, rad(.7)) && near(a.tilt, rad(1.3)), "Latched movement");
    button(SDL_BUTTON_RIGHT, true);
    button(SDL_BUTTON_RIGHT, false);
    move(3, -11);
    a = input.frame(.001, true);
    require(a.forward && !a.looking && !a.pan && !a.tilt, "Second click returns to forward flight");
    button(SDL_BUTTON_RIGHT, true);
    windowEvent(input, SDL_WINDOWEVENT_FOCUS_LOST);
    windowEvent(input, SDL_WINDOWEVENT_FOCUS_GAINED);
    require(!input.frame(.001, true).looking, "Focus loss releases latched camera");
    button(SDL_BUTTON_RIGHT, true);
    input.liveView(false);
    button(SDL_BUTTON_RIGHT, true);
    move(-8, -16);
    require(!input.frame(.001, true).looking, "Replay releases mouse");
}

struct VirtualPad {
    SDL_Joystick *handle{};
    SDL_JoystickID id = -1;

    explicit VirtualPad(Uint16 product) {
        SDL_VirtualJoystickDesc d{};
        d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        d.naxes = SDL_CONTROLLER_AXIS_MAX;
        d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        d.axis_mask = (1 << d.naxes) - 1;
        d.button_mask = (1 << d.nbuttons) - 1;
        d.vendor_id = 0xf1e3;
        d.product_id = product;
        d.name = "ExploraFly3 virtual test controller";
        int index = SDL_JoystickAttachVirtualEx(&d);
        require(index >= 0 && SDL_IsGameController(index), "Open virtual controller");
        handle = SDL_JoystickOpen(index);
        require(handle, "Open virtual joystick");
        id = SDL_JoystickInstanceID(handle);
    }

    void axis(SDL_GameControllerAxis i, Sint16 value) {
        require(!SDL_JoystickSetVirtualAxis(handle, i, value), "Write virtual axis");
    }

    void button(SDL_GameControllerButton i, bool pressed) {
        require(!SDL_JoystickSetVirtualButton(handle, i, pressed), "Write virtual button");
    }

    void detach() {
        for (int i = 0; i < SDL_NumJoysticks(); ++i) {
            if (SDL_JoystickGetDeviceInstanceID(i) == id) {
                SDL_JoystickClose(handle);
                handle = nullptr;
                require(!SDL_JoystickDetachVirtual(i), "Detach virtual joystick");
                return;
            }
        }
        require(false, "Virtual pad already detached");
    }
};

DeviceActions poll(Devices &input, bool focused = true) {
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
        input.handle(event);
    }
    return input.frame(.01, focused);
}

void padSampling(SDL_JoystickID controller) {
    struct Motion {
        int at;
        SDL_GameControllerAxis axis;
        Sint16 value;
    };

    constexpr Motion path[] = {
        {4, SDL_CONTROLLER_AXIS_LEFTY, 32767},         {9, SDL_CONTROLLER_AXIS_RIGHTX, 32767},
        {10, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767}, {13, SDL_CONTROLLER_AXIS_RIGHTX, 0},
        {41, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0},     {51, SDL_CONTROLLER_AXIS_LEFTY, 0},
        {78, SDL_CONTROLLER_AXIS_LEFTX, -32768},       {103, SDL_CONTROLLER_AXIS_LEFTX, 0},
        {112, SDL_CONTROLLER_AXIS_RIGHTY, -32768},     {128, SDL_CONTROLLER_AXIS_RIGHTY, 0},
    };
    for (int fps : {10, 59, 144, 240, 500, 1000}) {
        Devices input(nullptr, {});
        poll(input);
        require(input.controller() == controller, "Correct pad for axis scheduling");
        Timeline t;
        size_t next = 0;
        int64_t now = 0;
        V3 sum{};
        double pan = 0, tilt = 0;
        for (int64_t f = 1; now < 200 * ms; ++f) {
            int64_t end = f * 1000 * ms / fps;
            while (next < std::size(path) && path[next].at * ms <= end) {
                auto movement = path[next++];
                SDL_Event e{};
                e.caxis.type = SDL_CONTROLLERAXISMOTION;
                e.caxis.which = controller;
                e.caxis.timestamp = start + movement.at;
                e.caxis.axis = movement.axis;
                e.caxis.value = movement.value;
                input.handle(e);
            }
            auto a = input.frame((end - now) * 1.e-9, true, start + Uint32(end / ms));
            pan += a.pan;
            tilt += a.tilt;
            input.prepare(t, end - now, Speed::half);
            t.advance(end - now, Speed::half, [&](auto) {
                auto p = input.sample();
                sum += V3{p.pitch, p.roll, p.yaw} * Timeline::step;
            });
            now = end;
        }
        require(length(sum - V3{.047, -.025, .031} * .5) < 1.e-12, "Analog duty at half speed");
        require(near(pan, rad(150) * .004) && near(tilt, rad(110) * .016),
                "Look follows wall time across render rates");
    }
    // The thumb is forward during the first key press only, then during
    // and after the second. It must take over exactly when the key lifts.
    Devices input(nullptr, {});
    poll(input);
    auto axis = [&](Uint32 stamp, Sint16 value) {
        SDL_Event e{};
        e.caxis.type = SDL_CONTROLLERAXISMOTION;
        e.caxis.which = controller;
        e.caxis.timestamp = stamp;
        e.caxis.axis = SDL_CONTROLLER_AXIS_LEFTY;
        e.caxis.value = value;
        input.handle(e);
    };
    key(input, SDL_SCANCODE_H, true);
    key(input, SDL_SCANCODE_S, true);
    axis(0, -32768);
    key(input, SDL_SCANCODE_S, false, 2);
    axis(2, 0);
    key(input, SDL_SCANCODE_S, true, 5);
    axis(5, -32768);
    key(input, SDL_SCANCODE_S, false, 7);
    axis(9, 0);
    Timeline t;
    input.frame(.009, true, 9);
    input.prepare(t, 9 * ms, Speed::normal);
    t.advance(9 * ms, Speed::normal, [&](auto tick) {
        require(near(input.sample().pitch, tick ? .16 : .48), "Sub-tick analog takeover");
    });
}

void gamepad() {
    require(!SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER), "SDL game controller subsystem");
    VirtualPad a(1);
    padSampling(a.id);
    {
        Devices input(nullptr, {});
        poll(input);
        require(input.controller() == a.id, "Detect pre-existing controller");
        a.axis(SDL_CONTROLLER_AXIS_LEFTX, 1024);
        a.axis(SDL_CONTROLLER_AXIS_LEFTY, -1024);
        poll(input);
        auto p = input.sample();
        require(!p.pitch && !p.roll && !p.yaw, "Deadzone and trigger rest");
        a.axis(SDL_CONTROLLER_AXIS_LEFTX, -32768);
        a.axis(SDL_CONTROLLER_AXIS_LEFTY, 32767);
        a.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
        poll(input);
        p = input.sample();
        require(near(p.pitch, std::sqrt(.5)) && near(p.roll, -p.pitch) && near(p.yaw, 1),
                "Radial flight endpoint, backward pull, trigger");
        a.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
        a.button(SDL_CONTROLLER_BUTTON_X, true);
        a.button(SDL_CONTROLLER_BUTTON_B, true);
        a.button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true);
        a.button(SDL_CONTROLLER_BUTTON_A, true);
        a.button(SDL_CONTROLLER_BUTTON_Y, true);
        a.button(SDL_CONTROLLER_BUTTON_START, true);
        a.button(SDL_CONTROLLER_BUTTON_BACK, true);
        a.button(SDL_CONTROLLER_BUTTON_DPAD_UP, true);
        auto actions = poll(input);
        p = input.sample();
        require(!p.yaw && p.brake == 1 && p.level && p.boost > 0, "Pad holds and opposed triggers");
        require(actions.camera && actions.center && actions.pause && actions.region &&
                    actions.zoom == 1,
                "Pad edges");
        require(!poll(input).camera, "Held A does not repeat");

        windowEvent(input, SDL_WINDOWEVENT_FOCUS_LOST);
        poll(input, false);
        require(!input.sample().pitch, "Pad inactive on blur");
        windowEvent(input, SDL_WINDOWEVENT_FOCUS_GAINED);
        poll(input);
        a.axis(SDL_CONTROLLER_AXIS_LEFTX, -32000);
        poll(input);
        p = input.sample();
        require(!p.roll && !p.pitch && !p.level && !p.brake, "Still-held pad suppressed");
        a.axis(SDL_CONTROLLER_AXIS_LEFTX, 0);
        a.axis(SDL_CONTROLLER_AXIS_LEFTY, 0);
        a.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        a.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
        a.button(SDL_CONTROLLER_BUTTON_B, false);
        poll(input);
        a.axis(SDL_CONTROLLER_AXIS_LEFTX, 32767);
        a.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
        a.button(SDL_CONTROLLER_BUTTON_B, true);
        poll(input);
        p = input.sample();
        require(near(p.roll, 1) && near(p.yaw, -1) && p.brake == 1, "Neutral re-arms held pad");

        VirtualPad b(2);
        b.axis(SDL_CONTROLLER_AXIS_LEFTX, -32768);
        poll(input);
        require(input.controller() == a.id && input.sample().roll > .99, "Ignore other gamepad");
        key(input, SDL_SCANCODE_S, true);
        a.detach();
        poll(input);
        p = input.sample();
        require(input.controller() == b.id && !p.roll && !p.yaw && !p.brake && p.pitch > 0,
                "Unplug fallback preserves keyboard, clears pad");
        b.axis(SDL_CONTROLLER_AXIS_LEFTX, 0);
        poll(input);
        b.axis(SDL_CONTROLLER_AXIS_LEFTX, -32768);
        poll(input);
        require(input.sample().roll < -.99, "Fallback pad re-armed");
        SDL_Event remap{};
        remap.cdevice.type = SDL_CONTROLLERDEVICEREMAPPED;
        remap.cdevice.which = b.id;
        input.handle(remap);
        poll(input);
        require(input.sample().roll == 0, "Remap disarms stale axes");
        b.detach();
        poll(input);
        require(input.controller() == -1, "Final controller removed");

        VirtualPad c(1);
        poll(input);
        require(input.controller() == c.id && a.id != c.id, "Hotplug new instance");
        c.axis(SDL_CONTROLLER_AXIS_RIGHTX, 32767);
        c.axis(SDL_CONTROLLER_AXIS_RIGHTY, -32768);
        poll(input);
        auto look = poll(input);
        require(look.looking && near(look.pan, rad(150) * .01 * std::sqrt(.5)) &&
                    near(look.tilt, rad(110) * .01 * std::sqrt(.5)),
                "Independent right stick");
        c.detach();
        require(!poll(input).looking, "Unplug clears camera motion");
    }
    {
        Devices input(nullptr, {.invertPitch = true,
                                .invertLook = true,
                                .swapSticks = true,
                                .inner = .1,
                                .outer = .9,
                                .expo = 0});
        VirtualPad d(2);
        poll(input);
        d.axis(SDL_CONTROLLER_AXIS_RIGHTY, -16384);
        d.axis(SDL_CONTROLLER_AXIS_LEFTY, 32767);
        poll(input);
        require(near(input.sample().pitch, .5), "Swapped, inverted linear flight axis");
        require(near(poll(input).tilt, rad(1.1)), "Swapped, inverted look axis");
        d.axis(SDL_CONTROLLER_AXIS_RIGHTY, 0);
        d.axis(SDL_CONTROLLER_AXIS_LEFTY, 0);
        poll(input);
        input.sample();
        char guid[33]{}, mapping[256]{};
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(d.handle), guid, sizeof guid);
        std::snprintf(mapping, sizeof mapping,
                      "%s,Flight test,leftx:a2,lefty:a3,rightx:a0,righty:a1,a:b1,b:b0,", guid);
        require(SDL_GameControllerAddMapping(mapping) >= 0, "Install SDL mapping");
        poll(input);
        d.button(SDL_CONTROLLER_BUTTON_B, true);
        d.axis(SDL_CONTROLLER_AXIS_LEFTX, 32767);
        auto action = poll(input);
        auto p = input.sample();
        require(action.camera && !p.brake && near(p.roll, 1), "Live SDL axis and button remap");
        d.detach();
        poll(input);
    }
    require(SDL_WasInit(SDL_INIT_GAMECONTROLLER), "Balanced SDL init references");
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    require(!SDL_WasInit(SDL_INIT_GAMECONTROLLER), "Controller ownership released");
}

void settings() {
    SDL_setenv("FLY_INVERT_PITCH", "1", 1);
    SDL_setenv("FLY_STICK_EXPO", "0.75", 1);
    SDL_setenv("FLY_STICK_DEADZONE", "0.3invalid", 1);
    SDL_setenv("FLY_STICK_LIMIT", "nan", 1);
    SDL_setenv("FLY_GAMEPAD", "0", 1);
    auto profile = DeviceSettings::environment();
    require(profile.invertPitch && !profile.gamepad && profile.expo == .75 &&
                profile.inner == .105 && profile.outer == .97,
            "Finite settings or defaults");
}

void response() {
    double worst = 0;
    for (double inner : {0., .05, .25, .45}) {
        for (double outer : {.5, .82, 1.}) {
            for (double expo : {0., .35, 1.}) {
                V3 direction = unit({3, -4, 0});
                double previous = 0;
                for (int i = 0; i <= 32768; ++i) {
                    double r = i / 32768.;
                    auto v = stick(r * direction.x, r * direction.y, inner, outer, expo);
                    double d = length(v);
                    require(d + 1e-14 >= previous && d <= 1 + 1.e-14, "Custom curve monotone");
                    if (r <= inner || r >= outer) {
                        require(near(d, r <= inner ? 0. : 1.), "Curve limits");
                    }
                    worst = std::max(worst, length(v - direction * d));
                    previous = d;
                }
            }
        }
    }
    require(worst < 1.e-14, "Radial deflection preserves direction");
    require(!norm2(stick(-1, .2, .5, .5)), "Invalid ring returns neutral");
    std::printf("Devices · custom curves max lateral error %.3g · %zu bytes per reader\n", worst,
                sizeof(Devices));
}

void dummyWindow() {
    require(!SDL_InitSubSystem(SDL_INIT_VIDEO), "Headless video");
    require(std::string_view(SDL_GetCurrentVideoDriver()) == "dummy", "Dummy backend only");
    auto *w = SDL_CreateWindow("test", 0, 0, 100, 100, SDL_WINDOW_HIDDEN);
    require(w, "Dummy window");
    {
        Devices input(w, {.gamepad = false});
        Uint32 id = SDL_GetWindowID(w);
        windowEvent(input, SDL_WINDOWEVENT_FOCUS_GAINED, id);
        SDL_Event e{};
        e.button.type = SDL_MOUSEBUTTONDOWN;
        e.button.windowID = id;
        e.button.button = SDL_BUTTON_RIGHT;
        require(SDL_PushEvent(&e) == 1, "Push drag event");
        e = {};
        e.motion.type = SDL_MOUSEMOTION;
        e.motion.windowID = id;
        e.motion.xrel = 20;
        require(SDL_PushEvent(&e) == 1, "Push motion event");
        auto a = poll(input);
        require(near(a.pan, rad(2)), "Entering relative mode preserves queued delta");
        windowEvent(input, SDL_WINDOWEVENT_FOCUS_LOST, id);
        require(!SDL_GetRelativeMouseMode(), "Release capture on blur");
    }
    require(SDL_GetWindowID(w), "Input leaves window alive");
    SDL_DestroyWindow(w);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
} // namespace

int main() {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    SDL_setenv("SDL_JOYSTICK_HIDAPI", "0", 1);
    SDL_setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0xf1e3/0x0001,0xf1e3/0x0002", 1);
    require(!SDL_Init(0), "SDL init");
    shortcuts();
    controls();
    movingLever();
    timeline();
    pauses();
    dense();
    mouse();
    sweeps();
    response();
    gamepad();
    dummyWindow();
    settings();
    SDL_Quit();
    std::puts("Devices · keys, focus, camera, SDL virtual controllers and hotplug passed");
}
