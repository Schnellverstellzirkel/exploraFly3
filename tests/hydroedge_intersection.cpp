// CPU geometry audit. Reconstruct the indexed, geomorphed prepass and write
// its zero-height segments in region coordinates for comparison with surveys.
#include "journey.hpp"
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace fly;

namespace {
struct Vertex {
    V3 p;
    double h;
};

struct Projection {
    const Terrain &field;
    Camera camera;
    Lens lens;
    Point centre;
    VkExtent2D size;
    FILE *stream;
    double clearance;
    int tick;
    unsigned cuts{}, ends{};

    Vertex vertex(Patch patch, int u, int v) const {
        auto base = field.origin - camera.eye;
        double i = patch.x + u * patch.step, j = patch.y + v * patch.step;
        double x = base.x + gridStep * i, y = base.y + gridStep * j;
        double r = std::sqrt(std::max(clearance, x * x + y * y));
        double t = std::clamp((r / patch.range - .75) / (.9998 - .75), 0., 1.);
        double shift = patch.step * gridStep * t * t * (3. - 2. * t);
        x -= (u & 1) * shift;
        y -= (v & 1) * shift;
        double h = field.elevation(x + camera.eye.x, y + camera.eye.y);
        constexpr double earth = 6371000.;
        double q = x * x + y * y;
        double drop = q / (earth + std::sqrt(earth * earth - q));
        return {{x, y, h - camera.eye.z - drop}, h};
    }

    void triangle(const Vertex &a, const Vertex &b, const Vertex &c, double spacing) {
        V3 points[3];
        int n = 0;
        double range = 1;
        auto edge = [&](const Vertex &p, const Vertex &q) {
            if ((p.h > 0) != (q.h > 0)) {
                double t = p.h / (p.h - q.h);
                points[n++] = p.p + (q.p - p.p) * t;
                range = std::min(range, std::min(t, 1. - t));
            }
        };
        edge(a, b);
        edge(b, c);
        edge(c, a);
        if (n != 2 || norm2(points[0] - points[1]) < 1.e-10) {
            return;
        }
        auto mid = (points[0] + points[1]) * .5;
        if (dot(camera.axes.forward, mid) <= 0.) {
            return;
        }
        auto projected = lens.project(mid);
        if (std::abs(projected.x) > 1 || std::abs(projected.y) > 1) {
            return;
        }
        auto first = camera.eye + points[0] - centre;
        auto second = camera.eye + points[1] - centre;
        auto x = lens.project(points[0]);
        auto y = lens.project(points[1]);
        std::fprintf(stream, "%d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.4f %.6f\n", tick,
                     first.x, first.y, second.x, second.y, (x.x + 1) * .5 * size.width,
                     (x.y + 1) * .5 * size.height, (y.x + 1) * .5 * size.width,
                     (y.y + 1) * .5 * size.height, spacing, range);
        ++cuts;
        ends += range < .05;
    }

    void audit(const Tiles &trees, double density) {
        std::vector<Patch> patches(maxPatches);
        double aspect = double(size.width) / size.height;
        int n = trees.select(field, camera, aspect, density, clearance, patches);
        for (int i = 0; i < n; i++) {
            Vertex grid[patchCells + 1][patchCells + 1];
            auto p = patches[i];
            double spacing = p.step * gridStep;
            for (int y = 0; y <= patchCells; y++) {
                for (int x = 0; x <= patchCells; x++) {
                    grid[y][x] = vertex(p, x, y);
                }
            }
            for (int y = 0; y < patchCells; y++) {
                for (int x = 0; x < patchCells; x++) {
                    triangle(grid[y][x], grid[y][x + 1], grid[y + 1][x + 1], spacing);
                    triangle(grid[y][x], grid[y + 1][x + 1], grid[y + 1][x], spacing);
                }
            }
        }
        auto p = camera.eye - centre;
        std::printf("t=%.2f eye %.1f %.1f %.1f fov %.1f pitch %.1f density %.1f patches %d cuts %d "
                    "pinned %.2f%%\n",
                    tick * Timeline::step, p.x, p.y, p.z, deg(camera.verticalFov),
                    deg(std::asin(camera.axes.forward.z)), density, n, cuts,
                    100. * ends / std::max(1u, cuts));
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 8) {
        throw std::invalid_argument("Expected FILE.efh OUTPUT.txt [one-based route] [density] [pan "
                                    "degrees] [tilt degrees] [zoom steps]");
    }
    Settings settings;
    settings.size = {2560, 1440};
    settings.single = true;
    settings.mount = 1;
    settings.route = argc >= 4 ? unsigned(std::stoi(argv[3]) - 1) : 0;
    Terrain field;
    loadWorld(field, settings);
    Journey journey(field, settings);
    journey.look(argc > 5 ? rad(std::stod(argv[5])) : 0., argc > 6 ? rad(std::stod(argv[6])) : 0.,
                 argc > 7 ? std::stod(argv[7]) : 0.);
    Terrain tested;
    tested.load({&argv[1], 1}, 1, field.origin + V3{regionWidth / 2, regionWidth / 2, 0});
    Tiles trees;
    trees.build(tested);
    auto centre = field.origin + V3{regionWidth / 2, regionWidth / 2, 0};
    auto stream = std::fopen(argv[2], "w");
    if (!stream) {
        throw std::runtime_error("Cannot write geometry");
    }
    for (unsigned t : {0, 5, 10, 15, 19, 20, 25, 30, 35, 40, 45, 50, 55}) {
        while (journey.tick < int64_t(t) * Timeline::hz) {
            journey.step({});
        }
        journey.sample(0.);
        auto c = journey.scene.camera;
        Projection frame{tested,
                         c,
                         c.lens(16. / 9.),
                         centre,
                         settings.size,
                         stream,
                         trees.clearance2(tested, c.eye),
                         int(journey.tick)};
        frame.audit(trees, argc >= 5 ? std::stod(argv[4]) : journey.scene.density);
    }
    if (std::fclose(stream)) {
        throw std::runtime_error("Geometry write failed");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
