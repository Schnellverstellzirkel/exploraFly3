#pragma once
#include "presentation-client.h"
#include <SDL2/SDL_syswm.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>
#include <vector>

// The optional benchmark tags each Wayland commit with a presentation feedback
// request. All callbacks use an independent event queue, sampled after GPU drain.
class Feedback {
    using Proxy = struct wp_presentation_feedback;

    struct Record {
        Proxy *request{};
        int64_t sampled{}, seen{};
        uint32_t refresh{}, flags{};
    };

    wl_display *display{};
    wl_surface *surface{};
    wl_event_queue *queue{};
    wl_registry *registry{};
    wp_presentation *timing{};
    clockid_t domain = -1;
    std::vector<Record> records;
    size_t commits{};

    int64_t now() const {
        timespec t{};
        if (clock_gettime(domain, &t)) {
            throw std::runtime_error("Unavailable Wayland presentation clock");
        }
        return t.tv_sec * 1'000'000'000ll + t.tv_nsec;
    }

    void roundtrip() const {
        if (wl_display_roundtrip_queue(display, queue) < 0) {
            throw std::runtime_error("Wayland feedback connection lost");
        }
    }

    static void global(void *ptr, wl_registry *r, uint32_t name, const char *type, uint32_t) {
        auto &self = *static_cast<Feedback *>(ptr);
        if (!self.timing && !std::strcmp(type, wp_presentation_interface.name)) {
            self.timing = static_cast<wp_presentation *>(
                wl_registry_bind(r, name, &wp_presentation_interface, 1));
            static const wp_presentation_listener listener{
                [](void *p, wp_presentation *, uint32_t clock) {
                    static_cast<Feedback *>(p)->domain = clockid_t(clock);
                }};
            wp_presentation_add_listener(self.timing, &listener, &self);
        }
    }

    static void release(void *ptr, Proxy *p) {
        wp_presentation_feedback_destroy(p);
        static_cast<Record *>(ptr)->request = nullptr;
    }

    static void seen(void *ptr, Proxy *p, uint32_t hi, uint32_t lo, uint32_t ns, uint32_t refresh,
                     uint32_t, uint32_t, uint32_t flags) {
        auto &r = *static_cast<Record *>(ptr);
        r.seen = int64_t((uint64_t(hi) << 32) | lo) * 1'000'000'000ll + ns;
        r.refresh = refresh;
        r.flags = flags;
        release(ptr, p);
    }

  public:
    Feedback() = default;
    Feedback(const Feedback &) = delete;
    Feedback &operator=(const Feedback &) = delete;

    ~Feedback() {
        for (auto &r : records) {
            if (r.request) {
                wp_presentation_feedback_destroy(r.request);
            }
        }
        if (timing) {
            wp_presentation_destroy(timing);
        }
        if (registry) {
            wl_registry_destroy(registry);
        }
        if (queue) {
            wl_event_queue_destroy(queue);
        }
    }

    void open(SDL_Window *window, int count) {
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WAYLAND) {
            throw std::runtime_error("Feedback requires a native Wayland window");
        }
        display = info.info.wl.display;
        surface = info.info.wl.surface;
        queue = wl_display_create_queue(display);
        registry = wl_display_get_registry(display);
        if (!queue || !registry) {
            throw std::runtime_error("Unavailable Wayland registry");
        }
        wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(registry), queue);
        static const wl_registry_listener listener{global, [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(registry, &listener, this);
        roundtrip();
        roundtrip();
        if (domain == -1) {
            throw std::runtime_error("Compositor lacks wp_presentation");
        }
        records.resize(count);
    }

    void sample(int i) { records[i].sampled = now(); }

    void commit() {
        auto &r = records.at(commits++);
        r.request = wp_presentation_feedback(timing, surface);
        static const wp_presentation_feedback_listener listener{[](void *, Proxy *, wl_output *) {},
                                                                seen, release};
        wp_presentation_feedback_add_listener(r.request, &listener, &r);
    }

    void report(int warm) {
        if (commits != records.size()) {
            throw std::runtime_error("Unmatched present requests");
        }
        auto end = now() + 200'000'000;
        for (;;) {
            roundtrip();
            if (now() >= end || std::none_of(records.begin(), records.end(),
                                             [](const auto &r) { return r.request; })) {
                break;
            }
            SDL_Delay(1);
        }
        std::vector<double> lag, cadence;
        uint32_t flags = 0, refresh = 0;
        size_t pending = 0;
        int64_t last = 0;
        for (size_t i = size_t(warm); i < records.size(); ++i) {
            auto &r = records[i];
            if (r.request) {
                ++pending;
            } else if (r.seen) {
                lag.push_back(double(r.seen - r.sampled) * 1e-6);
                if (last) {
                    cadence.push_back(double(r.seen - last) * 1e-6);
                }
                last = r.seen;
                flags |= r.flags;
                refresh = r.refresh;
            }
        }
        printf("feedback clock=%d visible=%zu/%zu pending=%zu flags=%x refresh_ns=%u\n",
               int(domain), lag.size(), records.size() - warm, pending, flags, refresh);
        auto distribution = [](const char *name, std::vector<double> &values) {
            if (values.empty()) {
                return;
            }
            double sum = 0;
            for (double v : values) {
                sum += v;
            }
            std::sort(values.begin(), values.end());
            auto q = [&](double p) { return values[size_t(p * (values.size() - 1))]; };
            printf("%-10s %.5f %.5f %.5f %.5f %.5f\n", name, sum / values.size(), q(.5), q(.95),
                   q(.99), q(1));
        };
        distribution("sample", lag);
        distribution("cadence", cadence);
    }
};
