#include "devices.hpp"
#include <cstdio>

using namespace fly;

namespace {
constexpr int64_t ms = 1'000'000;
constexpr double period = 1000. * Timeline::step;

struct Error {
    double squared{}, worst{};
    int dropped{}, trials{};

    void observe(double held, int width) {
        double error = held - width;
        squared += error * error;
        worst = std::max(worst, std::abs(error));
        dropped += held == 0;
        ++trials;
    }

    void print() const {
        std::printf(" %7.3f %7.3f %3d/%d ", std::sqrt(squared / trials), worst, dropped, trials);
    }
};

void press(Devices &input, int timestamp, bool down, SDL_Scancode code = SDL_SCANCODE_W) {
    SDL_Event e{};
    e.key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.timestamp = timestamp;
    e.key.keysym.scancode = code;
    input.handle(e);
}

void measure(int fps, int start, int width, Error &latest, Error &pushed, Error &timestamped) {
    Devices ideal(nullptr, {.gamepad = false}), poll(nullptr, {.gamepad = false});
    // Isolate resampling from the nonlinear keyboard pressure assist.
    for (auto *input : {&ideal, &poll}) {
        press(*input, 0, true, SDL_SCANCODE_H);
        input->sample();
    }

    Timeline t;
    double raw = 0, pending = 0, precise = 0;
    int64_t now = 0;
    bool held = false;
    for (int64_t f = 1; now < 200 * ms; ++f) {
        auto end = f * 1000 * ms / fps;
        auto time = Uint32(end / ms);
        if (now < start * ms && start * ms <= end) {
            press(ideal, start, true);
            press(poll, time, true);
            held = true;
        }
        if (now < (start + width) * ms && (start + width) * ms <= end) {
            press(ideal, start + width, false);
            press(poll, time, false);
            held = false;
        }
        for (auto *input : {&ideal, &poll}) {
            input->frame((end - now) * 1.e-9, true, time);
            input->prepare(t, end - now, Timeline::Speed::normal);
        }
        t.advance(end - now, Timeline::Speed::normal, [&](auto) {
            raw += held ? period : 0.;
            pending += poll.sample().pitch * period;
            precise += ideal.sample().pitch * period;
        });
        now = end;
    }
    latest.observe(raw, width);
    pushed.observe(pending, width);
    timestamped.observe(precise, width);
}
} // namespace

int main() {
    std::puts("              Latest held             Stamp at poll          Stamp at transition");
    std::puts(
        "FPS      RMS     Max   Lost        RMS     Max   Lost        RMS     Max   Lost (ms)");
    for (int fps : {30, 60, 120, 144, 240, 360, 480, 1000}) {
        Error latest, pushed, timestamped;
        for (int start = 1; start <= 100; ++start) {
            for (int duration : {1, 3, 7, 16, 33, 67}) {
                measure(fps, start, duration, latest, pushed, timestamped);
            }
        }
        std::printf("%4d", fps);
        latest.print();
        pushed.print();
        timestamped.print();
        std::puts("");
        if (pushed.dropped || timestamped.worst > 1.e-10) {
            return 1;
        }
    }
}
