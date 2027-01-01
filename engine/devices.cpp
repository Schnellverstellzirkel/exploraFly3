#include "devices.hpp"
#include <charconv>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace fly {
namespace {
constexpr int64_t ms = 1'000'000;
constexpr int64_t tick = Timeline::denominator;
constexpr uint32_t up = 1, down = 2, left = 4, right = 8, yawLeft = 16, yawRight = 32;
constexpr uint32_t faster = 64, slower = 128, brake = 256, level = 512;
constexpr uint32_t glide = 1024, direct = 2048, modes = glide | direct;
constexpr uint32_t padMore = 4096, padLess = 8192, padBrake = 16384, padLevel = 32768;
constexpr uint32_t padMask = padMore | padLess | padBrake | padLevel;
constexpr uint32_t surge = 1u << 16;

double setting(const char *name, double fallback) {
    if (const char *s = std::getenv(name)) {
        double value;
        const char *end = s + std::char_traits<char>::length(s);
        auto result = std::from_chars(s, end, value);
        if (result.ec == std::errc{} && result.ptr == end && std::isfinite(value)) {
            return value;
        }
    }
    return fallback;
}

double unitAxis(Sint16 value) {
    return value * (value < 0 ? 1. / 32768. : 1. / 32767.);
}

double trigger(Sint16 value) {
    double t = std::clamp((unitAxis(value) - .03) / .94, 0., 1.);
    return t * t * (2. - t);
}

int direction(uint32_t bits, uint32_t plus, uint32_t minus) {
    return int(bool(bits & plus)) - int(bool(bits & minus));
}

V3 keyboard(uint32_t bits) {
    return {double(direction(bits, up, down)), double(direction(bits, right, left)),
            double(direction(bits, yawRight, yawLeft))};
}

int throttle(uint32_t bits) {
    return direction(bits, faster | padMore, slower | padLess);
}

// Handling weights the pad by the fraction left over after keyboard input.
// Supply the mean over that free interval, excluding simultaneous deflection.
double freeMean(double duty, double weighted) {
    if (weighted == 0. || duty == 0.) {
        return weighted;
    }
    double free = 1. - std::abs(duty);
    return free > 0. ? std::clamp(weighted / free, -1., 1.) : 0.;
}
} // namespace

DeviceSettings DeviceSettings::environment() {
    DeviceSettings s;
    s.gamepad = setting("FLY_GAMEPAD", 1) != 0;
    s.invertPitch = setting("FLY_INVERT_PITCH", 0) != 0;
    s.invertLook = setting("FLY_INVERT_LOOK", 0) != 0;
    s.swapSticks = setting("FLY_SWAP_STICKS", 0) != 0;
    s.inner = setting("FLY_STICK_DEADZONE", s.inner);
    s.outer = setting("FLY_STICK_LIMIT", s.outer);
    s.expo = setting("FLY_STICK_EXPO", s.expo);
    s.mouseDegrees = setting("FLY_MOUSE_DEGREES", s.mouseDegrees);
    return s;
}

Devices::Devices(SDL_Window *window, DeviceSettings settings) : profile(settings) {
    auto limit = [](double &v, double low, double high, double fallback) {
        v = std::isfinite(v) ? std::clamp(v, low, high) : fallback;
    };
    limit(profile.inner, 0, .45, .105);
    limit(profile.outer, .5, 1, .97);
    limit(profile.expo, 0, 1, .56);
    limit(profile.mouseDegrees, .001, 2, .1);
    windowId = window ? SDL_GetWindowID(window) : 0;
    focused = !window || (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);
    controllers = profile.gamepad && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    if (controllers) {
        discover();
    }
}

Devices::~Devices() {
    capture(false);
    if (controllers) {
        disconnect();
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    }
}

bool Devices::assisted() const {
    return !(live.buttons & direct);
}

void Devices::capture(bool enabled) {
    if (enabled == captureRequested || !windowId) {
        return;
    }
    captureRequested = enabled;
    if (!enabled) {
        if (captured) {
            SDL_SetRelativeMouseMode(SDL_FALSE);
        }
        captured = false;
    } else if (!SDL_GetRelativeMouseMode()) {
        captured = SDL_SetRelativeMouseMode(SDL_TRUE) == 0;
    }
}

void Devices::release() {
    capture(false);
    freeLook = false;
    packets.clear();
    actions = {.quit = actions.quit};
    keys.reset();
    live.buttons &= modes;
    live.axes = {};
    handling.reset();
    look = {};
    syncPad = pad != nullptr;
    settle();
}

void Devices::liveView(bool enabled) {
    if (enabled == liveCamera) {
        return;
    }
    capture(false);
    freeLook = false;
    liveCamera = enabled;
}

void Devices::focus(bool active) {
    if (focused && !active) {
        release();
    }
    focused = active;
}

void Devices::reset() {
    boost = 0;
    live.buttons &= direct;
    release();
}

void Devices::connect(int index) {
    if (pad || !controllers || index < 0 || !SDL_IsGameController(index)) {
        return;
    }
    pad = SDL_GameControllerOpen(index);
    if (pad) {
        padId = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
        if (padId < 0) {
            disconnect();
        } else {
            syncPad = true;
        }
    }
}

void Devices::discover() {
    for (int i = 0, n = SDL_NumJoysticks(); i < n && !pad; ++i) {
        connect(i);
    }
}

void Devices::disarmPad() {
    // Drop stale deflections, including the unfinished tick. A held key
    // remains live even when the corresponding pad button was also down.
    auto clear = [](State &s) {
        s.buttons &= ~padMask;
        s.axes = {};
    };
    clear(live);
    clear(current);
    for (unsigned i = first; i < count; ++i) {
        clear(changes[i].state);
        changes[i].pressed &= ~padMask;
    }
    padInput = look = {};
    syncPad = true;
}

void Devices::disconnect() {
    if (pad) {
        disarmPad();
        SDL_GameControllerClose(pad);
        pad = nullptr;
        padId = -1;
        syncPad = false;
    }
}

void Devices::readPad() {
    // On attach, remapping or refocus require each held control to return
    // to neutral once. An off-center look stick never locks out the rudder.
    for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; ++i) {
        padButtons[i] = SDL_GameControllerGetButton(pad, SDL_GameControllerButton(i));
    }
    for (int i = 0; i < SDL_CONTROLLER_AXIS_MAX; ++i) {
        raw[i] = SDL_GameControllerGetAxis(pad, SDL_GameControllerAxis(i));
    }
    blocked = 0;
    for (unsigned i = 0; i < 4; i += 2) {
        if (norm2(stick(unitAxis(raw[i]), unitAxis(raw[i + 1]), profile.inner, profile.outer)) >
            0) {
            blocked |= 1u << i;
        }
    }
    for (unsigned i = 4; i < raw.size(); ++i) {
        if (trigger(raw[i]) > 0) {
            blocked |= 1u << i;
        }
    }
    syncPad = false;
}

void Devices::axis(Uint8 index, Sint16 value, Uint32 stamp) {
    if (index >= raw.size()) {
        return;
    }
    raw[index] = value;
    unsigned base = index < 4 ? index & ~1u : index;
    if (blocked & (1u << base)) {
        if (base < 4 ? norm2(stick(unitAxis(raw[base]), unitAxis(raw[base + 1]), profile.inner,
                                   profile.outer)) > 0
                     : trigger(value) > 0) {
            return;
        }
        blocked &= ~(1u << base);
    }
    if (live.axes[index] != value) {
        live.axes[index] = value;
        queue(stamp);
    }
}

void Devices::button(const SDL_ControllerButtonEvent &event) {
    unsigned code = event.button;
    bool pressed = event.type == SDL_CONTROLLERBUTTONDOWN;
    if (code >= padButtons.size() || padButtons[code] == pressed) {
        return;
    }
    padButtons[code] = pressed;
    uint32_t bit{};
    switch (code) {
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        bit = padMore;
        break;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        bit = padLess;
        break;
    case SDL_CONTROLLER_BUTTON_B:
        bit = padBrake;
        break;
    case SDL_CONTROLLER_BUTTON_X:
        bit = padLevel;
        break;
    }
    if (bit) {
        live.buttons = pressed ? live.buttons | bit : live.buttons & ~bit;
        queue(event.timestamp, pressed ? bit : 0);
    } else if (pressed) {
        switch (code) {
        case SDL_CONTROLLER_BUTTON_A:
            actions.camera = true;
            break;
        case SDL_CONTROLLER_BUTTON_Y:
            actions.center = true;
            break;
        case SDL_CONTROLLER_BUTTON_START:
            actions.pause = true;
            break;
        case SDL_CONTROLLER_BUTTON_BACK:
            actions.region = true;
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
            ++actions.zoom;
            break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
            --actions.zoom;
            break;
        }
    }
}

void Devices::key(const SDL_KeyboardEvent &event) {
    unsigned code = event.keysym.scancode;
    bool pressed = event.type == SDL_KEYDOWN;
    if (code >= keys.size() || keys[code] == pressed ||
        (pressed && (event.repeat || (event.keysym.mod & (KMOD_ALT | KMOD_GUI))))) {
        return;
    }
    // On Wayland, SDL can reissue held modifiers immediately after keyboard
    // entry. A Shift held in another app must not start a speed boost.
    if (entering && pressed &&
        (code == SDL_SCANCODE_LSHIFT || code == SDL_SCANCODE_RSHIFT || code == SDL_SCANCODE_LCTRL ||
         code == SDL_SCANCODE_RCTRL)) {
        return;
    }
    keys[code] = pressed;
    if (pressed) {
        if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_6) {
            actions.mount = int(code) - SDL_SCANCODE_1;
        } else if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_6) {
            actions.mount = int(code) - SDL_SCANCODE_KP_1;
        }
        switch (code) {
        case SDL_SCANCODE_ESCAPE:
            actions.quit = true;
            break;
        case SDL_SCANCODE_F11:
            actions.fullscreen = true;
            break;
        case SDL_SCANCODE_V:
            actions.vsync = true;
            break;
        case SDL_SCANCODE_F4:
            actions.glasses = !actions.glasses;
            break;
        case SDL_SCANCODE_F8:
            actions.hints = !actions.hints;
            break;
        case SDL_SCANCODE_F5:
            actions.screenshot = true;
            break;
        case SDL_SCANCODE_P:
            actions.pause = true;
            break;
        case SDL_SCANCODE_F1:
            actions.help = true;
            break;
        case SDL_SCANCODE_F2:
            actions.performance = true;
            break;
        case SDL_SCANCODE_F3:
            actions.telemetry = true;
            break;
        case SDL_SCANCODE_LEFTBRACKET:
            actions.slower = true;
            break;
        case SDL_SCANCODE_RIGHTBRACKET:
            actions.faster = true;
            break;
        case SDL_SCANCODE_PERIOD:
            actions.step = true;
            break;
        case SDL_SCANCODE_F6:
            actions.record = true;
            break;
        case SDL_SCANCODE_F7:
            actions.play = true;
            break;
        case SDL_SCANCODE_R:
            actions.reset = true;
            break;
        case SDL_SCANCODE_TAB:
            actions.region = true;
            break;
        case SDL_SCANCODE_C:
            actions.camera = true;
            break;
        case SDL_SCANCODE_G:
        case SDL_SCANCODE_H:
            live.buttons ^= code == SDL_SCANCODE_G ? glide : direct;
            queue(event.timestamp);
            return;
        }
    }
    uint32_t bits = live.buttons & (padMask | modes);
    bits |= (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) ? down : 0;
    bits |= (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) ? up : 0;
    bits |= keys[SDL_SCANCODE_A] ? left : 0;
    bits |= keys[SDL_SCANCODE_D] ? right : 0;
    bits |= keys[SDL_SCANCODE_Q] ? yawLeft : 0;
    bits |= keys[SDL_SCANCODE_E] ? yawRight : 0;
    bits |= keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT] ? surge : 0;
    bits |= keys[SDL_SCANCODE_PAGEUP] || keys[SDL_SCANCODE_KP_PLUS] ? faster : 0;
    bits |= keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL] || keys[SDL_SCANCODE_PAGEDOWN] ||
                    keys[SDL_SCANCODE_KP_MINUS]
                ? slower
                : 0;
    bits |= keys[SDL_SCANCODE_SPACE] ? brake : 0;
    bits |= keys[SDL_SCANCODE_L] ? level : 0;
    if (bits != live.buttons) {
        uint32_t rising = bits & ~live.buttons;
        live.buttons = bits;
        queue(event.timestamp, rising);
    }
}

void Devices::handle(const SDL_Event &event) {
    switch (event.type) {
    case SDL_QUIT:
        actions.quit = true;
        break;
    case SDL_WINDOWEVENT:
        if (event.window.windowID != windowId) {
            return;
        }
        switch (event.window.event) {
        case SDL_WINDOWEVENT_FOCUS_GAINED:
            focus(true);
            entering = true;
            break;
        case SDL_WINDOWEVENT_FOCUS_LOST:
        case SDL_WINDOWEVENT_HIDDEN:
        case SDL_WINDOWEVENT_MINIMIZED:
            focus(false);
            break;
        case SDL_WINDOWEVENT_CLOSE:
            actions.quit = true;
            break;
        }
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (focused && event.key.windowID == windowId) {
            key(event.key);
        }
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if (focused && event.button.windowID == windowId &&
            event.button.which != SDL_TOUCH_MOUSEID) {
            bool pressed = event.type == SDL_MOUSEBUTTONDOWN;
            if (liveCamera && pressed && event.button.button == SDL_BUTTON_RIGHT) {
                freeLook = !freeLook;
                if (!freeLook) {
                    actions.forward = true;
                    packets.clear();
                }
            } else if (event.button.button == SDL_BUTTON_MIDDLE && pressed) {
                freeLook = false;
                packets.clear();
                actions.center = true;
            }
        }
        break;
    case SDL_MOUSEMOTION:
        if (freeLook && event.motion.windowID == windowId &&
            event.motion.which != SDL_TOUCH_MOUSEID) {
            packets.push(event.motion.timestamp, event.motion.xrel, event.motion.yrel);
        }
        break;
    case SDL_MOUSEWHEEL:
        if (focused && event.wheel.windowID == windowId && event.wheel.which != SDL_TOUCH_MOUSEID) {
            double y = event.wheel.preciseY;
            if (y == 0.) {
                y = event.wheel.y;
            }
            if (std::isfinite(y)) {
                actions.zoom += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -y : y;
            }
        }
        break;
    case SDL_CONTROLLERDEVICEADDED:
        connect(event.cdevice.which); // Device index here only.
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        if (pad && event.cdevice.which == padId) {
            disconnect();
            discover();
        }
        break;
    case SDL_CONTROLLERDEVICEREMAPPED:
        if (pad && event.cdevice.which == padId) {
            disarmPad();
        }
        break;
    case SDL_CONTROLLERAXISMOTION:
        if (focused && pad && !syncPad && event.caxis.which == padId) {
            axis(event.caxis.axis, event.caxis.value, event.caxis.timestamp);
        }
        break;
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
        if (focused && pad && !syncPad && event.cbutton.which == padId) {
            button(event.cbutton);
        }
        break;
    }
}

V3 Devices::deflection(const State &state, bool camera) const {
    int i = camera != profile.swapSticks ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX;
    double x = unitAxis(state.axes[i]);
    double y = unitAxis(state.axes[i + 1]);
    // Pulling the flight stick back raises the nose. Look follows the thumb.
    bool invert = camera ? !profile.invertLook : profile.invertPitch;
    return stick(x, invert ? -y : y, profile.inner, profile.outer, profile.expo);
}

void Devices::queue(Uint32 stamp, uint32_t pressed) {
    if (count > assigned && changes[count - 1].time == stamp) {
        changes[count - 1].state = live;
        changes[count - 1].pressed |= pressed;
        return;
    }
    if (count == capacity && first) {
        std::move(changes.begin() + first, changes.end(), changes.begin());
        count -= first;
        assigned -= first;
        first = 0;
    }
    if (count == capacity) {
        // A stall longer than the simulation cap or a producer flooding SDL.
        // Preserve releases and the freshest snapshot in bounded space.
        ++dropped;
        if (count == assigned) {
            settle();
        } else {
            --count;
        }
    }
    changes[count++] = {stamp, live, pressed};
}

void Devices::apply(const State &state) {
    if ((state.buttons ^ current.buttons) & direct) {
        handling.reset();
    }
    if (state.buttons & glide) {
        boost = 0;
    }
    current = state;
    auto stickInput = deflection(state, false);
    double rudder = trigger(state.axes[SDL_CONTROLLER_AXIS_TRIGGERRIGHT]) -
                    trigger(state.axes[SDL_CONTROLLER_AXIS_TRIGGERLEFT]);
    padInput = {stickInput.y, stickInput.x, rudder};
}

void Devices::settle() {
    first = assigned = count = 0;
    cursor = 0;
    apply(live);
}

int64_t Devices::age(int64_t stamp, int64_t span) const {
    // Uint32 subtraction wraps correctly at the SDL_GetTicks boundary.
    int64_t offset = int32_t(lastMs - Uint32(stamp)) * ms + phase;
    return std::clamp(offset, int64_t{}, span);
}

DeviceActions Devices::frame(double seconds, bool active, Uint32 wallMs) {
    focus(active);
    entering = false;
    if (pad && !SDL_GameControllerGetAttached(pad)) {
        disconnect();
        discover();
    }
    if (focused && syncPad) {
        readPad();
    }
    // SDL_SetRelativeMouseMode flushes queued motion. Wait until after
    // polling so even a click and motion in one batch reaches the camera.
    capture(freeLook);
    lastMs = wallMs;
    int64_t span = std::isfinite(seconds) ? std::llround(std::clamp(seconds, 0., .1) * 1e9) : 0;
    phase = (phase + span) % ms;
    actions.mouse = packets.drain(wallMs, phase, rad(profile.mouseDegrees));
    auto motion = actions.mouse.total();
    actions.pan = motion.x;
    actions.tilt = motion.y;
    // Integrate the right stick in wall time. Mouse events already describe
    // distances and never get multiplied by a frame interval.
    if (pad && focused) {
        V3 area{};
        int64_t remaining = span;
        for (unsigned i = assigned; i < count; ++i) {
            int64_t after = age(changes[i].time, remaining);
            area += look * double(remaining - after);
            look = deflection(changes[i].state, true);
            remaining = after;
        }
        area += look * double(remaining);
        actions.pan += area.x * (rad(150) * 1e-9);
        actions.tilt += area.y * (rad(110) * 1e-9);
    }
    actions.chart = focused && liveCamera && keys[SDL_SCANCODE_N];
    actions.looking = freeLook || actions.pan != 0 || actions.tilt != 0 || norm2(look) > 0;
    return std::exchange(actions, DeviceActions{});
}

void Devices::prepare(const Timeline &timeline, int64_t elapsedNs, Timeline::Speed speed) {
    if (!count) {
        return;
    }
    if (speed == Timeline::Speed::paused || !focused) {
        // Keep only the controls still held when play resumes.
        settle();
        return;
    }

    // Already scheduled changes in the unfinished tick survive zero-tick
    // render frames and speed changes. New events use this frame's speed.
    int64_t span = std::clamp(elapsedNs, int64_t{}, Timeline::limit);
    int64_t scale = Timeline::hz * int(speed);
    int64_t tail = timeline.remainder;
    unsigned n = 0;
    for (unsigned i = first; i < count; ++i) {
        Change change = changes[i];
        if (i < assigned) {
            change.time -= cursor;
        } else {
            int64_t at = timeline.remainder + (span - age(change.time, span)) * scale;
            change.time = tail = std::max(tail, at);
        }
        if (n && changes[n - 1].time == change.time) {
            changes[n - 1].state = change.state;
            changes[n - 1].pressed |= change.pressed;
        } else {
            changes[n++] = change;
        }
    }
    first = 0;
    count = assigned = n;
    cursor = 0;
}

Pilot Devices::sample(Throttle mode) {
    if (!focused) {
        return {};
    }
    if (assigned < count) {
        settle(); // Manual single stepping without Timeline::advance.
    }
    double delta = 0.;
    auto power = [&](uint32_t bits, double part) {
        if (mode == Throttle::rate) {
            delta += direction(bits, faster | padMore | surge, slower | padLess) * part;
        } else if (!(current.buttons & glide)) {
            boost = std::clamp(boost + (Timeline::step / 2.5) * throttle(bits) * part, 0., 1.);
        }
    };
    // A held control skips both temporal mixing and the per-axis division.
    if (!count || changes[first].time >= cursor + tick) {
        if (count) {
            cursor += tick;
        }
        uint32_t bits = current.buttons;
        power(bits, 1.);
        Pilot target{padInput.x,
                     padInput.y,
                     padInput.z,
                     mode == Throttle::rate ? delta : boost,
                     (bits & (brake | padBrake)) ? 1. : 0.,
                     !(bits & glide),
                     bool(bits & (level | padLevel)),
                     bool(bits & surge),
                     true};
        return handling.update(keyboard(bits), target, !(bits & direct));
    }
    V3 keyDuty{}, analog{};
    double brakeDuty = 0;
    bool leveling = false, accelerate = false;
    auto accumulate = [&](int64_t duration) {
        double part = double(duration) / double(tick);
        uint32_t bits = current.buttons;
        V3 digital = keyboard(bits);
        keyDuty += digital * part;
        analog += V3{digital.x ? 0. : padInput.x, digital.y ? 0. : padInput.y,
                     digital.z ? 0. : padInput.z} *
                  part;
        if (bits & (brake | padBrake)) {
            brakeDuty += part;
        }
        leveling |= bits & (level | padLevel);
        accelerate |= bits & surge;
        power(bits, part);
    };

    // Split only at actual changes.
    int64_t at = cursor;
    cursor += tick;
    uint32_t taps = 0;
    while (first < assigned && changes[first].time < cursor) {
        const auto &change = changes[first++];
        if (change.time > at) {
            accumulate(change.time - at);
            at = change.time;
        }
        taps |= change.pressed & ~(current.buttons | change.state.buttons);
        apply(change.state);
    }
    accumulate(cursor - at);
    if (taps) {
        // SDL2 may timestamp both edges in the same poll. Give such a tap
        // one simulation tick, independent of how many ticks this frame has.
        keyDuty += keyboard(taps);
        if (taps & (brake | padBrake)) {
            brakeDuty = 1.;
        }
        leveling |= taps & (level | padLevel);
        accelerate |= taps & surge;
        power(taps, 1.);
    }
    if (first == count) {
        first = assigned = count = 0;
        cursor = 0;
    }
    Pilot target{freeMean(keyDuty.x, analog.x),
                 freeMean(keyDuty.y, analog.y),
                 freeMean(keyDuty.z, analog.z),
                 mode == Throttle::rate ? std::clamp(delta, -1., 1.) : boost,
                 std::min(brakeDuty, 1.),
                 !(current.buttons & glide),
                 leveling,
                 accelerate,
                 true};
    return handling.update(keyDuty, target, !(current.buttons & direct));
}
} // namespace fly
