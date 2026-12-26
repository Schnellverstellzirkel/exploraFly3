#include "crowns.hpp"
#include "views.hpp"
#include <algorithm>
#include <cstdio>

namespace {
using namespace fly;

struct Metric {
    std::vector<double> samples;

    void print(const char *label) {
        if (samples.empty()) {
            return;
        }
        std::sort(samples.begin(), samples.end());
        auto q = [&](double f) { return samples[size_t(f * (samples.size() - 1))]; };
        printf(" %s %.2f/%.2f/%.2f", label, q(.1), q(.5), q(.9));
    }
};

struct Area {
    const char *name;
    int x, y, w, h;
    Metric height, diameter, slant, pixels, width;
    int occluded{};

    void print() {
        printf("%s at (%d,%d), %d×%d  n %zu terrain-occluded %d ·", name, x, y, w, h,
               height.samples.size(), occluded);
        height.print("height m");
        diameter.print("diameter m");
        slant.print("slant m");
        pixels.print("height px");
        width.print("width px");
        puts("");
    }
};

double drop(V3 v) {
    double q = v.x * v.x + v.y * v.y;
    return q / (6371000. + std::sqrt(6371000. * 6371000. - q));
}

bool hidden(const Terrain &field, const Camera &c, V3 apex) {
    double distance = length(apex);
    V3 ray = apex / distance;
    for (double d = 5; d < distance - 1; d += 5) {
        V3 v = ray * d;
        Point p = c.eye + v;
        if (p.z + drop(v) < field.ground(p)) {
            return true;
        }
    }
    return false;
}
} // namespace

int main() try {
    auto view = reference("olden");
    Terrain field;
    field.load({&view.map, 1}, 1);
    Camera camera = view.scene.camera;
    auto lens = camera.lens(double(view.extent.width) / view.extent.height);
    Area areas[] = {{"wooded headland", 330, 374, 284, 174},
                    {"shadowed crowns", 388, 399, 116, 94},
                    {"forest edge", 186, 492, 202, 128},
                    {"pasture", 168, 583, 300, 188}};
    for (auto c : readCrowns()) {
        double x = 2800 + (c.x + .5) / 16, y = 1000 + (c.y + .5) / 16;
        double h = c.height / 6., r = c.radius / 32.;
        V3 centre = Point{x, y, field.elevation(x, y)} - camera.eye;
        centre.z -= drop(centre);
        V3 apex = centre + zenith * h;
        double depth = dot(apex, camera.axes.forward);
        if (depth <= 0) {
            continue;
        }
        V3 p = lens.project(apex), q = lens.project(centre);
        double px = (p.x + 1) * view.extent.width * .5, py = (p.y + 1) * view.extent.height * .5;
        for (auto &area : areas) {
            if (px < area.x || py < area.y || px >= area.x + area.w || py >= area.y + area.h) {
                continue;
            }
            if (hidden(field, camera, apex)) {
                ++area.occluded;
                continue;
            }
            area.height.samples.push_back(h);
            area.diameter.samples.push_back(2 * r);
            area.slant.samples.push_back(length(apex));
            area.pixels.samples.push_back(
                .5 * std::hypot((p.x - q.x) * view.extent.width, (p.y - q.y) * view.extent.height));
            area.width.samples.push_back(r * view.extent.width / (depth * lens.right.w));
        }
    }
    printf("Apex projections, ignoring tree/tree occlusion · p10/p50/p90\n");
    for (auto &a : areas) {
        a.print();
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
