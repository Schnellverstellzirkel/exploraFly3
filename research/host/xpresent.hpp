#pragma once
#include <SDL2/SDL_syswm.h>
#include <X11/extensions/Xpresent.h>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <vector>

// Use an independent connection so that SDL never consumes the diagnostic
// events. An X-server pixmap completion can precede compositor presentation.
class Feedback {
    Display *display{};
    XID subscription{};
    Window window{};
    int opcode{};
    std::vector<int64_t> samples;
    std::vector<XPresentCompleteNotifyEvent> completed;

    static int64_t now() {
        timespec t{};
        if (clock_gettime(CLOCK_MONOTONIC, &t)) {
            throw std::runtime_error("No monotonic clock");
        }
        return t.tv_sec * 1'000'000'000ll + t.tv_nsec;
    }

    void collect() {
        while (XPending(display)) {
            XEvent event;
            XNextEvent(display, &event);
            auto &cookie = event.xcookie;
            if (event.type != GenericEvent || cookie.extension != opcode ||
                !XGetEventData(display, &cookie)) {
                continue;
            }
            if (cookie.evtype == PresentCompleteNotify) {
                auto *reply = static_cast<XPresentCompleteNotifyEvent *>(cookie.data);
                if (reply->kind == PresentCompleteKindPixmap && reply->eid == subscription) {
                    completed.push_back(*reply);
                }
            }
            XFreeEventData(display, &cookie);
        }
    }

  public:
    Feedback() = default;
    Feedback(const Feedback &) = delete;
    Feedback &operator=(const Feedback &) = delete;

    ~Feedback() {
        if (display) {
            if (subscription) {
                XPresentFreeInput(display, window, subscription);
            }
            XCloseDisplay(display);
        }
    }

    void open(SDL_Window *target, int count) {
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(target, &info) || info.subsystem != SDL_SYSWM_X11) {
            throw std::runtime_error("X Present feedback requires an X11 window");
        }
        window = info.info.x11.window;
        display = XOpenDisplay(DisplayString(info.info.x11.display));
        int event, error;
        if (!display || !XPresentQueryExtension(display, &opcode, &event, &error)) {
            throw std::runtime_error("Missing X Present extension");
        }
        subscription = XPresentSelectInput(display, window, PresentCompleteNotifyMask);
        XSync(display, False);
        samples.resize(count);
        completed.reserve(count);
    }

    void sample(int i) {
        if (i && i % 128 == 0) {
            collect();
        }
        samples[i] = now();
    }

    void commit() {}

    void report(int warm) {
        auto until = now() + 250'000'000;
        for (;;) {
            collect();
            if (completed.size() >= samples.size() || now() >= until) {
                break;
            }
            SDL_Delay(1);
        }
        printf("X Present · %zu/%zu completions including warmup\n", completed.size(),
               samples.size());
        if (completed.size() != samples.size()) {
            return;
        }
        // X Present serials are client-defined. Only attempt correlation when
        // this driver reports a unique contiguous sequence and compatible UST.
        uint32_t first = UINT32_MAX;
        for (auto &reply : completed) {
            first = std::min(first, reply.serial_number);
        }
        std::vector<bool> used(samples.size());
        std::vector<double> lag;
        std::vector<uint64_t> cycles;
        int copies = 0, flips = 0, skipped = 0, suboptimal = 0;
        auto end = now();
        for (auto &reply : completed) {
            auto index = reply.serial_number - first;
            auto time = int64_t(reply.ust) * 1000;
            if (index >= samples.size() || used[index] || time < samples[index] || time > end) {
                puts("No trustworthy serial or monotonic timestamp correspondence");
                return;
            }
            used[index] = true;
            if (index < uint32_t(warm)) {
                continue;
            }
            if (reply.mode == PresentCompleteModeSkip) {
                ++skipped;
                continue;
            }
            copies += reply.mode == PresentCompleteModeCopy;
            flips += reply.mode == PresentCompleteModeFlip;
            suboptimal += reply.mode == PresentCompleteModeSuboptimalCopy;
            lag.push_back(double(time - samples[index]) * 1e-6);
            cycles.push_back(reply.msc);
        }
        std::sort(cycles.begin(), cycles.end());
        auto n = std::unique(cycles.begin(), cycles.end()) - cycles.begin();
        printf("X Present · copy %d · flip %d · suboptimal %d · skip %d · distinct MSC %td\n",
               copies, flips, suboptimal, skipped, n);
        if (!lag.empty()) {
            std::sort(lag.begin(), lag.end());
            auto q = [&](double p) { return lag[size_t(p * (lag.size() - 1))]; };
            printf("Estimated sample to X completion · p50 %.4f ms · p95 %.4f ms · p99 %.4f ms\n",
                   q(.5), q(.95), q(.99));
        }
    }
};
