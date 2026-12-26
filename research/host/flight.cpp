#include "host.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

#ifdef FLY_FEEDBACK
#ifdef FLY_XPRESENT
#include "xpresent.hpp"
#else
#include "feedback.hpp"
#endif
static Feedback *feedback;
#endif
using namespace fly;
using Clock = std::chrono::steady_clock;

namespace {
double submitMs, presentMs;

double ms(Clock::time_point a, Clock::time_point b = Clock::now()) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

struct Reading {
    double acquire, record, submit, present, wall;
    double gpu, resolve, release;
};

void sample(Reading &r, const Times &t) {
    if (t.count >= 2) {
        r.gpu = t.total;
        r.resolve = t.ms[t.count - 2];
        r.release = t.ms[t.count - 1];
    }
}

void animate(Scene &scene, double t) {
    scene.time = t;
    scene.camera.eye = {-4400. + 102. * t, 9230. - 38. * t, 160. + 5. * t};
    double yaw = rad(113. + 8. * std::sin(.6 * t)), bank = rad(-16. * std::cos(.6 * t));
    scene.camera.axes = orientation(yaw, rad(-8), .7 * bank);
    auto &a = scene.aircraft;
    a.visible = true;
    a.centre = scene.camera.eye + scene.camera.axes.forward * 23.;
    a.axes = orientation(yaw, rad(3), bank);
    a.rpm = 900;
    a.frontAngle = std::remainder(t * 2 * pi * a.rpm / 60., 2 * pi);
    a.rearAngle = rad(42.) - a.frontAngle;
}
} // namespace

// Observe WSI call durations without adding timers to the shipping host.
extern "C" VkResult __real_vkQueueSubmit2(VkQueue, uint32_t, const VkSubmitInfo2 *, VkFence);

extern "C" VkResult __wrap_vkQueueSubmit2(VkQueue q, uint32_t n, const VkSubmitInfo2 *s,
                                          VkFence f) {
    auto before = Clock::now();
    auto r = __real_vkQueueSubmit2(q, n, s, f);
    submitMs = ms(before);
    return r;
}

extern "C" VkResult __real_vkQueuePresentKHR(VkQueue, const VkPresentInfoKHR *);

extern "C" VkResult __wrap_vkQueuePresentKHR(VkQueue q, const VkPresentInfoKHR *p) {
    auto before = Clock::now();
#ifdef FLY_FEEDBACK
    feedback->commit();
#endif
    auto r = __real_vkQueuePresentKHR(q, p);
    presentMs = ms(before);
    return r;
}

int main(int argc, char **argv) try {
    int n = argc > 1 ? std::atoi(argv[1]) : 120;
    int warm = argc > 2 ? std::atoi(argv[2]) : 30;
    std::string_view sequence = argc > 3 ? argv[3] : "01";
    bool vsync = argc > 4 && std::atoi(argv[4]);
    bool trace = argc <= 5 || std::atoi(argv[5]);
    if (n < 2 || n > 10000 || warm < 1 || warm > 1000 || sequence.empty() ||
        sequence.find_first_not_of("01") != std::string_view::npos) {
        throw std::runtime_error("host-flight [frames warmup sequence vsync trace]");
    }
    Host host;
    host.open("ExploraFly3 · flight timing", 1280, 720, false, vsync, trace);
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(host.gpu, field, host.extent);
    HostDrain guard{host};
    puts("Contains modified Copernicus Sentinel data 2018 · assets/SOURCES.md");
    printf("Fjord · adapted from © Kartverket CC BY 4.0 · %s %ux%u · mode %d · %zu images\n",
           SDL_GetCurrentVideoDriver(), host.extent.width, host.extent.height, host.mode,
           host.imageCount());
    std::vector<Reading> rows(n);
    std::vector<double> sorted(n);
    Scene scene;
    scene.light.sun = orientation(rad(175), rad(19)).forward;
    std::array<Frame *, framesInFlight> slots{};
    for (char route : sequence) {
        renderer.optics.sampling.reset();
#ifdef FLY_FEEDBACK
        Feedback clock;
        clock.open(host.window, n + warm);
        feedback = &clock;
#endif
        Clock::time_point start{};
        int direct = 0, retries = 0;
        for (int i = -warm; i < n; ++i) {
            if (i == 0) {
                host.drain();
                start = Clock::now();
            }
            auto before = Clock::now();
            Frame *frame;
            do {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    if (event.type == SDL_QUIT) {
                        return 0;
                    }
                    host.handle(event);
                }
                frame = host.acquire(route == '1');
                if (!frame && ++retries > 5 * n + 100) {
                    throw std::runtime_error("Repeated image acquisition timeouts");
                }
            } while (!frame);
            auto acquired = Clock::now();
#ifdef FLY_FEEDBACK
            clock.sample(i + warm);
#endif
            if (i >= int(framesInFlight)) {
                sample(rows[i - framesInFlight], frame->report);
            }
            animate(scene, double(i + warm) / 180.);
            auto cmd = frame->begin();
            renderer.record(cmd, frame->index, field, scene, frame);
            auto recorded = Clock::now();
            host.present(renderer.final);
            if (i >= 0) {
                direct += frame->screen.direct;
                slots[i % framesInFlight] = frame;
                rows[i] = {ms(before, acquired), ms(acquired, recorded), submitMs, presentMs,
                           ms(before)};
            }
        }
        host.drain();
        double total = ms(start);
        for (int i = n - int(framesInFlight); i < n; ++i) {
            sample(rows[i], slots[i % framesInFlight]->report);
        }
        printf("request=%c direct=%d/%d retries=%d submitted/s=%.2f steady_ms=%.4f\n", route,
               direct, n, retries, n * 1000. / total, total / n);
        auto report = [&](const char *name, double Reading::*fieldValue) {
            double sum = 0;
            for (int i = 0; i < n; ++i) {
                sum += (sorted[i] = rows[i].*fieldValue);
            }
            std::sort(sorted.begin(), sorted.end());
            auto q = [&](double p) { return sorted[size_t((n - 1) * p)]; };
            printf("%-10s %.5f %.5f %.5f %.5f %.5f\n", name, sum / n, q(.5), q(.95), q(.99), q(1));
        };
        printf("ms         mean    p50      p95     p99     max\n");
        report("acquire", &Reading::acquire);
        report("record", &Reading::record);
        report("submit", &Reading::submit);
        report("present", &Reading::present);
        report("wall", &Reading::wall);
        if (trace) {
            report("GPU", &Reading::gpu);
            report("resolve", &Reading::resolve);
            report("release", &Reading::release);
        }
#ifdef FLY_FEEDBACK
        clock.report(warm);
#endif
        fflush(stdout);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
