#include "empennage-pair.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
size_t first, count, full, omitted;

struct Sample {
    double cast, draw;
};

Sample measureAircraft(const Times &t) {
    Sample sample{};
    for (uint32_t i = 0; i < t.count; ++i) {
        std::string_view name(t.names[i]);
        if (name == "Wyvern") {
            sample.draw = t.ms[i] * 1000;
        }
        if (name == "hull shadow") {
            sample.cast = t.ms[i] * 1000;
        }
    }
    if (!sample.cast || !sample.draw) {
        throw std::runtime_error("Missing aircraft timestamps");
    }
    return sample;
}

double quantile(const std::vector<double> &x, double t) {
    double r = t * (x.size() - 1);
    auto i = size_t(r);
    return std::lerp(x[i], x[std::min(i + 1, x.size() - 1)], r - i);
}

template <class F> void report(const char *label, const std::vector<Sample> &data, F get) {
    std::vector<double> base, fitted, delta;
    for (size_t i = 0; i < data.size(); i += 4) {
        double a = get(data[i]), b = get(data[i + 1]), c = get(data[i + 2]), d = get(data[i + 3]);
        base.insert(base.end(), {a, d});
        fitted.insert(fitted.end(), {b, c});
        delta.push_back(.5 * ((b - a) + (c - d)));
    }
    for (auto v : {&base, &fitted, &delta}) {
        std::sort(v->begin(), v->end());
    }
    printf("%s (%zu frames) us base p50/p95 %.2f/%.2f fitted %.2f/%.2f paired delta "
           "p05/p25/p50/p75/p95 %.2f/%.2f/%.2f/%.2f/%.2f\n",
           label, data.size(), quantile(base, .5), quantile(base, .95), quantile(fitted, .5),
           quantile(fitted, .95), quantile(delta, .05), quantile(delta, .25), quantile(delta, .5),
           quantile(delta, .75), quantile(delta, .95));
}
} // namespace

namespace fly::wyvern {
void recordFittings(Builder &b) {
    first = b.indices.size();
    if (!std::getenv("NO_TAIL_FITTINGS")) {
        empennage(b);
    }
    count = b.indices.size() - first;
}

void appendControl(Builder &b) {
    if (!count) {
        return;
    }
    full = b.indices.size();
    if (b.transparent != full || b.beginRotors < first + count || b.hull < first + count) {
        throw std::runtime_error("Tail range outside expected exterior interval");
    }
    // Equal index streams under the same offset swap isolate the size of
    // the scheduling noise relative to this small batch of triangles.
    omitted = std::getenv("EMPENNAGE_NULL") ? 0 : count;
    b.indices.resize(full + full - omitted);
    auto start = b.indices.begin();
    std::copy_n(start, first, start + full);
    std::copy(start + first + omitted, start + full, start + full + first);
}
} // namespace fly::wyvern

void timeFittings(const Gpu &gpu, Renderer &renderer, const Terrain &field, Scene scene,
                  int frames) {
    if (!count || frames % 4) {
        throw std::runtime_error("Use multiples of four with all fittings");
    }
    if (!omitted) {
        printf("Matched control, both streams include tail fittings.\n");
    }
    auto &mesh = renderer.aircraft;
    auto offset = mesh.indexOffset;
    auto select = [&](bool fitted) {
        if (fitted == (mesh.indexOffset == offset)) {
            return;
        }
        mesh.indexOffset = fitted ? offset : offset + full * sizeof(uint32_t);
        for (auto end : {&mesh.exteriorEnd, &mesh.pilotEnd, &mesh.opaqueEnd, &mesh.end,
                         &mesh.beginRotors, &mesh.endRotors}) {
            if (fitted) {
                *end += omitted;
            } else {
                *end -= omitted;
            }
        }
    };
    Frames queue;
    queue.create(gpu, true);
    constexpr int warm = 32;
    std::vector<Sample> samples(frames);
    for (int i = -warm; i < frames; ++i) {
        auto &slot = queue.slots[(i + warm) % framesInFlight];
        slot.wait();
        if (i >= int(framesInFlight)) {
            samples[i - framesInFlight] = measureAircraft(slot.report);
        }
        select((i & 3) == 1 || (i & 3) == 2);
        // Keep rotor phase and weather time fixed inside each ABBA block.
        scene.time = (i + warm) / 4 / 240.;
        double angle = scene.time * scene.aircraft.rpm * pi / 30.;
        scene.aircraft.frontAngle = angle;
        scene.aircraft.rearAngle = wyvern::rearOffset - angle;
        auto cmd = slot.begin();
        renderer.record(cmd, slot.index, field, scene, &slot);
        slot.submit();
    }
    queue.drain();
    for (int i = frames - int(framesInFlight); i < frames; ++i) {
        samples[i] = measureAircraft(queue.slots[(i + warm) % framesInFlight].report);
    }
    select(true);
    report("cast", samples, [](Sample x) { return x.cast; });
    report("draw", samples, [](Sample x) { return x.draw; });
    report("sum", samples, [](Sample x) { return x.cast + x.draw; });
}

void registeredCamera(Scene &scene) {
    auto read = []() {
        double d;
        if (std::scanf("%lf", &d) != 1 || !std::isfinite(d)) {
            throw std::runtime_error("Expected eye, axes and vertical FOV on stdin");
        }
        return d;
    };
    auto local = [&]() { return scene.aircraft.axes.world({read(), read(), read()}); };
    scene.camera.eye = scene.aircraft.centre + local();
    scene.camera.axes = {local(), local(), local()};
    scene.camera.verticalFov = read();
    scene.temporal = false;
}
