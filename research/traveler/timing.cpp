#include "approach.hpp"
#include "../engine/measure.hpp"
#include <charconv>
#include <string_view>
#include <vector>

using namespace fly;

int main(int argc, char **argv) try {
    auto arg = [&](int i, unsigned fallback, unsigned lo, unsigned hi) {
        if (i >= argc) {
            return fallback;
        }
        std::string_view s{argv[i]};
        unsigned n{};
        auto e = s.data() + s.size();
        auto r = std::from_chars(s.data(), e, n);
        if (r.ec != std::errc{} || r.ptr != e || n < lo || n > hi) {
            throw std::runtime_error("Invalid numeric argument");
        }
        return n;
    };
    unsigned w = arg(1, 1920, 128, 3840);
    unsigned start = arg(2, 0, 0, Approach::samples - 1);
    unsigned count = arg(3, Approach::samples - start, framesInFlight, Approach::samples - start);
    bool glasses = arg(4, 1, 0, 1);
    bool log = argc == 6 && std::string_view(argv[5]) == "--meter";
    if (w % 16 || (argc > 5 && !log)) {
        throw std::invalid_argument(
            "Use [width divisible by 16] [first frame] [count] [glasses] [--meter]");
    }
    std::vector<Exposure> readings(log ? count : 0);
    Gpu gpu;
    gpu.open();
    CameraPipeline camera;
    camera.allocateSensor(gpu, {w, w * 9 / 16});
    camera.createOptics(gpu);
    Approach approach;
    approach.create(gpu, camera);
    Frames queue;
    queue.create(gpu, true);
    printf("%u KERV %s from %u  ", w, glasses ? "glasses" : "clean", start);
    research::measureSequence(queue, count, 96, [&](Frame &f, unsigned i, bool warming) {
        double t = (start + (warming ? 0u : i)) / double(Approach::hz);
        f.begin();
        approach.record(f, camera, approach.sample(t), t, glasses);
        if (log && !warming) {
            readings[i] = camera.optics.exposure;
        }
    });
    if (log) {
        puts("# frame gain shutter_s iso transmission compression");
        for (unsigned i = 0; i < count; ++i) {
            const auto &m = readings[i];
            printf("%u %.9f %.9f %.4f %.6f %.6f\n", start + i, m.gain, m.shutter, m.iso,
                   m.transmission, m.compression);
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
