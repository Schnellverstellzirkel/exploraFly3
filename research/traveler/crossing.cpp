#include "approach.hpp"
#include "film.hpp"
#include "read_pack.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

using namespace fly;

namespace {
constexpr unsigned width = 1280, height = 720;
constexpr int hz = 60, count = hz * 6;

double contrast(const uint8_t *px, V3 location) {
    double x = (location.x + 1) * (.5 * width) - .5, y = (location.y + 1) * (.5 * height) - .5;
    int i = int(x), j = int(y);
    auto at = [&](int a, int b) {
        auto q = px + 4 * (b * width + a);
        return (q[0] + q[1]) * .5 - q[2];
    };
    return std::lerp(std::lerp(at(i, j), at(i + 1, j), x - i),
                     std::lerp(at(i, j + 1), at(i + 1, j + 1), x - i), y - j);
}

struct Probe {
    V3 centre, normal;
    double last{};
};
} // namespace

int main(int argc, char **argv) try {
    if (argc > 2) {
        return 2;
    }
    Gpu gpu;
    gpu.open();
    CameraPipeline camera;
    camera.allocateSensor(gpu, {width, height});
    camera.createOptics(gpu);
    Approach approach;
    approach.create(gpu, camera);
    RoadNetwork roads(readPack("assets/kerrville.roads.zst", 1u << 20), approach.coverBounds);
    if (roads.decks.empty()) {
        throw std::runtime_error("Need a bridge for the crossing study");
    }
    auto deck = *std::max_element(roads.decks.begin(), roads.decks.end(),
                                  [](auto &a, auto &b) { return a.halfLength < b.halfLength; });
    V3 origin{deck.x, deck.y, deck.z}, axis{deck.u, deck.v, 0.}, side{deck.v, -deck.u, 0.};
    std::vector<Probe> probes;
    for (auto &line : roads.lines) {
        for (size_t i = 1; i < line.nodes.size(); ++i) {
            auto a = line.nodes[i - 1], b = line.nodes[i];
            if (line.type != 1200) {
                continue;
            }
            V3 delta{b.x - a.x, b.y - a.y, 0.};
            V3 right = unit(cross(delta, zenith));
            for (int k = 0; k < 32; ++k) {
                V3 q = V3{a.x, a.y, deck.z} + delta * ((k + .5) / 32);
                if (length(q - origin) > deck.halfLength * .72) {
                    continue;
                }
                q.z = deck.elevation(q.x, q.y, -100.);
                probes.push_back({q, right});
            }
        }
    }
    if (probes.empty()) {
        throw std::runtime_error("Need a measured arterial crossing");
    }
    std::unique_ptr<Film> film;
    if (argc > 1) {
        film = std::make_unique<Film>(
            argv[1], width, height, hz, 1,
            FilmOptions{.credit = "Kerrville. USGS 3DEP, USDA NAIP and US Census TIGER/Line."});
    }
    Frames queue;
    queue.create(gpu, true);
    Buffer copy;
    copy.create(gpu, 4ull * width * height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    std::vector<double> energy, deltas;
    for (int i = -12; i < count; ++i) {
        double t = double(std::max(i, 0)) / hz;
        double s = (t - 3) * 29;
        V3 eye = origin + axis * s + side * (21 + .14 * s) + zenith * (18 + .0025 * s * s);
        V3 dir = unit(origin + axis * (.39 * s) - eye);
        ApproachView view{};
        view.camera = {{eye.x, eye.y, eye.z},
                       orientation(std::atan2(dir.x, dir.y), std::asin(dir.z), rad(.04 * s)),
                       rad(43),
                       .02};
        auto &f = queue.slots[(i + 12) % framesInFlight];
        f.wait();
        f.begin();
        approach.record(f, camera, view, t, false);
        if (i >= 0) {
            camera.final.readback(f.cmd, copy);
        }
        f.submit();
        if (i < 0) {
            continue;
        }
        f.wait();
        if (film) {
            auto pcm = film->pcm();
            std::fill(pcm.begin(), pcm.end(), 0.f);
            film->frame(copy.ptr);
        }
        // Integrate pigment above the adjacent road surface in metric
        // strips. Ignore compression by reading the actual render target.
        auto lens = view.camera.lens(double(width) / height);
        for (auto &p : probes) {
            V3 loc = lens.project(p.centre - eye);
            if (loc.z <= 0 || std::abs(loc.x) > .90 || std::abs(loc.y) > .88) {
                p.last = 0;
                continue;
            }
            double sum = 0;
            for (int j = -48; j <= 48; ++j) {
                if (std::abs(j) > 24 && std::abs(j) <= 36) {
                    continue;
                }
                V3 uv = lens.project(p.centre + p.normal * (j / 64.) - eye);
                if (std::abs(uv.x) >= .997 || std::abs(uv.y) >= .995) {
                    throw std::runtime_error("Lateral probe clipped");
                }
                double w = std::abs(j) <= 24 ? 1. : -49. / 24;
                sum += w * contrast(static_cast<const uint8_t *>(copy.ptr), uv) / 64.;
            }
            energy.push_back(sum);
            if (p.last != 0) {
                deltas.push_back(std::abs(sum - p.last));
            }
            p.last = sum;
        }
    }
    if (film) {
        film->finish();
    }
    std::sort(energy.begin(), energy.end());
    std::sort(deltas.begin(), deltas.end());
    double median = energy.at(energy.size() / 2);
    printf("%zu samples of %zu strips over %d frames. Median pigment %.3f. Normalized temporal "
           "change p50/95/99 ",
           energy.size(), probes.size(), count, median);
    for (double p : {.50, .95, .99}) {
        printf("%.2f%% ", 100 * deltas.at(size_t(p * deltas.size())) / median);
    }
    puts("");
    return 0;
} catch (std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
