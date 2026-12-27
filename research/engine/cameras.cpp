#include "journey.hpp"
#include "measure.hpp"
#include <charconv>
#include <cstdio>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
unsigned option(const char *arg, unsigned lo, unsigned hi) {
    std::string_view text{arg};
    unsigned n;
    auto end = text.data() + text.size();
    auto r = std::from_chars(text.data(), end, n);
    if (r.ec != std::errc{} || r.ptr != end || n < lo || n > hi) {
        throw std::invalid_argument("Invalid benchmark argument");
    }
    return n;
}

void run(const Terrain &field, Settings settings, Renderer &renderer, Frames &queue, unsigned count,
         unsigned mode) {
    settings.mount = mode == 0 ? 4 : 0;
    settings.glasses = mode == 2;
    Journey trip(field, settings);
    trip.surface.lakes = &renderer.contactLakes;
    for (int i = 0; i < 960; ++i) {
        trip.step({});
    }
    const char *names[]{"chase", "cockpit", "glasses"};
    printf("%u %s route %u  ", settings.size.width, names[mode], settings.route + 1);
    research::measureSequence(queue, count, 96, [&](Frame &f, unsigned, bool) {
        trip.step({});
        trip.sample(0.);
        trip.render(f, renderer);
    });
}
} // namespace

int main(int argc, char **argv) try {
    Settings settings;
    settings.single = true;
    unsigned width = argc > 1 ? option(argv[1], 0, 3840) : 0;
    unsigned count = argc > 2 ? option(argv[2], framesInFlight, Telemetry::window) : 480;
    unsigned only = argc > 3 ? option(argv[3], 0, 3) : 3;
    if (argc > 4) {
        settings.route = option(argv[4], 1, itinerary::routes.size()) - 1;
    }
    if (argc > 5 || (width && (width < 128 || width % 16))) {
        throw std::invalid_argument("Use [width divisible by 16 or 0] [frames] [mode] [route]");
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    loadWorld(field, settings);
    auto measure = [&](unsigned w) {
        settings.size = {w, w * 9 / 16};
        Renderer renderer;
        renderer.create(gpu, field, settings.size);
        Frames queue;
        queue.create(gpu, true);
        for (unsigned mode = 0; mode < 3; ++mode) {
            if (only == 3 || mode == only) {
                run(field, settings, renderer, queue, count, mode);
            }
        }
    };
    if (width) {
        measure(width);
    } else {
        measure(1920);
        measure(2560);
    }
} catch (const std::exception &error) {

    fprintf(stderr, "%s\n", error.what());
    return 1;
}
