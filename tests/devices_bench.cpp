#include "devices.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace fly;

static thread_local size_t allocations;
extern "C" void *__real__Znwm(size_t);
extern "C" void *__real__Znam(size_t);

extern "C" void *__wrap__Znwm(size_t n) {
    ++allocations;
    return __real__Znwm(n);
}

extern "C" void *__wrap__Znam(size_t n) {
    ++allocations;
    return __real__Znam(n);
}

namespace {
using Clock = std::chrono::steady_clock;

void check(bool ok) {
    if (!ok) {
        std::fprintf(stderr, "SDL test setup failed · %s\n", SDL_GetError());
        std::exit(1);
    }
}

template <class F> void measure(const char *name, F operation) {
    constexpr int n = 20000;
    std::array<int, n> durations;
    double sum = 0;
    for (int i = 0; i < 2048; ++i) {
        sum += operation(i);
    }
    const size_t before = allocations;
    for (int i = 0; i < n; ++i) {
        auto start = Clock::now();
        sum += operation(i);
        auto end = Clock::now();
        durations[i] = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    }
    size_t stock = allocations - before;
    std::sort(durations.begin(), durations.end());
    std::printf("%-26s %5d %5d %5d %5d ns  %lu allocations  %.3f\n", name, durations[n / 2],
                durations[n * 95 / 100], durations[n * 99 / 100], durations[n * 999 / 1000],
                static_cast<unsigned long>(stock), sum);
}

struct Driver {
    Devices input;
    Timeline timeline;
    int64_t ns{};

    explicit Driver(bool enablePad) : input(nullptr, {.gamepad = enablePad}) {}

    enum Stamp { live, simulated, eager };

    double advance(Stamp stamp = live) {
        constexpr int64_t frameNs = 4'166'667;
        ns += frameNs;
        auto a = stamp == live
                     ? input.frame(frameNs * 1.e-9, true)
                     : input.frame(frameNs * 1.e-9, true,
                                   stamp == eager ? SDL_GetTicks() : Uint32(ns / 1'000'000));
        input.prepare(timeline, frameNs, Timeline::Speed::normal);
        Pilot p;
        timeline.advance(frameNs, Timeline::Speed::normal, [&](auto) { p = input.sample(); });
        return p.pitch + p.roll + p.yaw + p.boost + p.brake + a.pan + a.tilt;
    }

    void pump() {
        SDL_Event e{};
        while (SDL_PollEvent(&e)) {
            input.handle(e);
        }
    }
};

void synthetic() {
    Driver d(false);
    measure("idle eager SDL_GetTicks", [&](int) { return d.advance(Driver::eager); });
    measure("idle frame + one tick", [&](int) { return d.advance(); });
    SDL_Event e{};
    e.key.type = SDL_KEYDOWN;
    e.key.timestamp = SDL_GetTicks();
    e.key.keysym.scancode = SDL_SCANCODE_W;
    d.input.handle(e);
    measure("held pitch", [&](int) { return d.advance(); });
    e.key.keysym.scancode = SDL_SCANCODE_D;
    measure("keyboard edge", [&](int i) {
        e.key.timestamp = (d.ns + 2'000'000) / 1'000'000;
        e.key.type = (i & 1) ? SDL_KEYUP : SDL_KEYDOWN;
        d.input.handle(e);
        return d.advance(Driver::simulated);
    });
    e = {};
    e.button.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_RIGHT;
    d.input.handle(e);
    e = {};
    e.motion.type = SDL_MOUSEMOTION;
    e.motion.xrel = 2;
    e.motion.yrel = 1;
    measure("34 mouse deltas", [&](int) {
        for (int j = 0; j < 34; ++j) {
            d.input.handle(e);
        }
        return d.advance();
    });
    check(!d.input.overruns());
}

void pad() {
    Driver d(true);
    d.pump();
    measure("poll SDL no pad", [&](int) {
        d.pump();
        return d.advance();
    });
    SDL_VirtualJoystickDesc virtualPad{};
    virtualPad.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    virtualPad.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    virtualPad.naxes = SDL_CONTROLLER_AXIS_MAX;
    virtualPad.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    virtualPad.vendor_id = 0xf1e3;
    virtualPad.product_id = 1;
    int index = SDL_JoystickAttachVirtualEx(&virtualPad);
    check(index >= 0);
    auto *handle = SDL_JoystickOpen(index);
    check(handle);
    d.pump();
    d.advance();
    check(d.input.controller() == SDL_JoystickInstanceID(handle));
    measure("pad held neutral", [&](int) { return d.advance(); });
    SDL_Event e{};
    e.caxis.type = SDL_CONTROLLERAXISMOTION;
    e.caxis.which = d.input.controller();
    measure("24 axes / 4 instants", [&](int i) {
        for (int j = 0; j < 4; ++j) {
            e.caxis.timestamp = d.ns / 1'000'000 + j + 1;
            for (int k = 0; k < SDL_CONTROLLER_AXIS_MAX; ++k) {
                e.caxis.axis = k;
                e.caxis.value = ((i * 13 + j * 7 + k) % 97) * 317;
                d.input.handle(e);
            }
        }
        return d.advance(Driver::simulated);
    });
    d.input.reset();
    d.pump();
    d.advance();
    measure("virtual pad + poll SDL", [&](int i) {
        SDL_JoystickSetVirtualAxis(handle, SDL_CONTROLLER_AXIS_LEFTX, (i % 800) * 75 - 30000);
        d.pump();
        return d.advance();
    });
    SDL_JoystickClose(handle);
    check(!SDL_JoystickDetachVirtual(index));
    check(!d.input.overruns());
}
} // namespace

int main() {
    check(SDL_SetMemoryFunctions(
              [](size_t n) {
                  ++allocations;
                  return std::malloc(n);
              },
              [](size_t n, size_t m) {
                  ++allocations;
                  return std::calloc(n, m);
              },
              [](void *p, size_t n) {
                  ++allocations;
                  return std::realloc(p, n);
              },
              std::free) == 0);
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_JOYSTICK_HIDAPI", "0", 1);
    SDL_setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0xf1e3/0x0001", 1);
    check(SDL_Init(SDL_INIT_EVENTS) == 0);
    std::puts("Per 240 Hz frame            p50   p95   p99 p99.9        main thread");
    measure("clock pair", [](int) {
        std::atomic_signal_fence(std::memory_order_seq_cst);
        return 0.;
    });
    measure("SDL_GetTicks", [](int) { return double(SDL_GetTicks()); });
    synthetic();
    pad();
    SDL_Quit();
}
