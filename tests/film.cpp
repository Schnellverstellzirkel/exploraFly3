#include "film.hpp"
#include "filmgpu.hpp"
#include "flight.hpp"
#include "mount.hpp"
#include "renderer.hpp"
#include "sound.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string_view>

using namespace fly;
using Clock = std::chrono::steady_clock;

int main(int argc, char **argv) try {
    static_assert(Sound::rate == Film::rate);
    if (argc < 2 || argc > 8) {
        throw std::invalid_argument("film OUTPUT.mp4|.mkv [frames width nvenc dump threads nv12]");
    }
    auto argument = [&](int i, unsigned fallback, unsigned min, unsigned max) {
        if (argc <= i) {
            return fallback;
        }
        auto end = argv[i] + std::string_view(argv[i]).size();
        unsigned result{};
        auto parsed = std::from_chars(argv[i], end, result);
        if (parsed.ec != std::errc{} || parsed.ptr != end || result < min || result > max) {
            throw std::invalid_argument("Bad film test argument");
        }
        return result;
    };
    const unsigned count = argument(2, 24, 1, 600), width = argument(3, 640, 320, 3840);
    const VkExtent2D size{width, width * 9 / 16};
    const bool nvenc = argument(4, 0, 0, 1);
    const bool dump = argument(5, 0, 0, 1);
    const unsigned threads = argument(6, 2, 1, 16);
    const bool nv12 = argument(7, 0, 0, 1);
    const std::string output(argv[1]);
    const size_t bytes = 4ull * size.width * size.height;
    if (width % 32 || (dump && count * bytes > 100 * 1024 * 1024)) {
        throw std::invalid_argument("Choose a multiple of 32 px and at most 100 MiB of raw dumps");
    }
    std::ofstream rgba, pcm;
    if (dump) {
        rgba.exceptions(std::ios::failbit | std::ios::badbit);
        pcm.exceptions(std::ios::failbit | std::ios::badbit);
        rgba.open(output + ".rgba", std::ios::binary);
        pcm.open(output + ".f32", std::ios::binary);
    }

    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    FilmNV12 packed;
    if (nv12) {
        packed.create(gpu, renderer.final);
    }
    std::array<Buffer, framesInFlight> copies;
    if (!nv12 || dump) {
        for (auto &copy : copies) {
            copy.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        }
    }
    Frames queue;
    queue.create(gpu);
    std::array<SoundState, framesInFlight> observations;
    Sound sound;
    Scene scene;
    scene.light.sun = orientation(rad(175), rad(19)).forward;
    auto aircraft = launch({-4400, 9230, 159}, rad(113), rad(-1), rad(-5));
    constexpr unsigned fps = 60;
    std::vector<double> timings, waits;
    timings.reserve(count);
    waits.reserve(count);
    Clock::time_point sendStart;

    auto submit = [&](unsigned i) {
        unsigned slot = i % framesInFlight;
        auto &frame = queue.slots[slot];
        scene.time = double(i) / fps;
        scene.aircraft = airView(aircraft);
        scene.camera = mount(Mount::fin).camera(scene.aircraft, rad(64));
        double ground = field.ground(aircraft.location);
        observations[slot] =
            soundOf(aircraft, scene.camera, false, aircraft.location.z - ground, ground <= 0.);
        auto cmd = frame.begin();
        renderer.record(cmd, slot, field, scene, &frame);
        if (nv12) {
            packed.record(cmd, slot);
        } else {
            renderer.final.readback(cmd, copies[slot]);
        }
        frame.mark("film readback");
        if (nv12 && dump) {
            renderer.final.readback(cmd, copies[slot]);
        }
        frame.submit();
        for (int tick = 0; tick < 4; ++tick) {
            integrate(aircraft, {.roll = .3, .boost = .4}, {}, 1. / 240.);
        }
    };
    auto video = [&](unsigned i) {
        if (i) {
            waits.push_back(
                std::chrono::duration<double, std::milli>(Clock::now() - sendStart).count());
        }
        if (i && i + framesInFlight - 1 < count) {
            submit(i + framesInFlight - 1);
        }
        auto slot = i % framesInFlight;
        auto &frame = queue.slots[slot];
        frame.wait();
        if (frame.report.count) {
            timings.push_back(frame.report.ms[frame.report.count - 1]);
        }
        const void *pixels = copies[slot].ptr;
        if (dump) {
            rgba.write(static_cast<const char *>(pixels), bytes);
        }
        return nv12 ? packed.pixels(slot) : pixels;
    };
    auto audio = [&](unsigned i, std::span<float> samples) {
        sound.render(observations[i % framesInFlight], samples.data(), int(samples.size() / 2));
        if (dump) {
            pcm.write(reinterpret_cast<const char *>(samples.data()), samples.size_bytes());
        }
        sendStart = Clock::now();
    };

    auto start = Clock::now();
    Film film(output, size.width, size.height, fps, 1,
              {.threads = threads, .nvenc = nvenc, .nv12 = nv12});
    for (unsigned i = 0; i < std::min(framesInFlight, count); ++i) {
        submit(i);
    }
    film.capture(count, video, audio);
    double duration = std::chrono::duration<double>(Clock::now() - start).count();
    if (dump) {
        rgba.close();
        pcm.close();
    }
    auto summarize = [](const char *name, std::vector<double> &values) {
        if (values.empty()) {
            return;
        }
        std::sort(values.begin(), values.end());
        auto q = [&](double p) { return values[size_t(p * (values.size() - 1))]; };
        printf(" %s p50/p95/max %.3f/%.3f/%.3f ms\n", name, q(.5), q(.95), q(1.));
    };
    printf("%u real frames, %ux%u, %.3f s incl. startup & flush, %.1f FPS · terrain adapted "
           "from © Kartverket\n",
           count, size.width, size.height, duration, count / duration);
    summarize(nv12 ? "GPU NV12" : "GPU RGBA", timings);
    summarize("Film::frame including FFmpeg backpressure", waits);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
