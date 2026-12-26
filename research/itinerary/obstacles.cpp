// Olden visual clearance, using the same launch and geometry sources as the game.
#include "sweep.hpp"
#include "forest.hpp"
#include "villages.hpp"
#include "lanes_bridge.hpp"
#include "wyvern.hpp"
#include <cstdio>

using namespace fly;
using namespace fly::itinerary;
using namespace fly::itinerary::verify;

namespace {
// Write each occupied cell's upper bound at its southwest sample. The
// sweep inspects every corner, so its neighbouring cells may inherit the
// same bound too. Add ten centimetres on each axis for quantization.
void addObject(Terrain &mask, Point p, double dx, double dy, double dz) {
    auto cell = [](double t, double origin) {
        return std::clamp(int(std::floor((t - origin) / gridStep)), 0, gridSide - 1);
    };
    int x0 = cell(p.x - dx - .10, mask.origin.x), x1 = cell(p.x + dx + .10, mask.origin.x);
    int y0 = cell(p.y - dy - .10, mask.origin.y), y1 = cell(p.y + dy + .10, mask.origin.y);
    auto h = std::ceil(16. * (p.z + dz + 128.1));
    require(h >= 0. && h <= UINT16_MAX, "Invalid height");
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            auto &v = mask.values[y * gridSide + x];
            v = std::max(v, uint16_t(h));
        }
    }
}

void scenery(const Terrain &field, Terrain &mask) {
    Forest forest;
    forest.survey(field);
    for (size_t i = 0; i < forest.pages.size(); ++i) {
        auto page = forest.pages[i];
        if (!page.count) {
            continue;
        }
        Point anchor = forest.origin + V3{double(i % forest.width * pageMetres),
                                          double(i / forest.width * pageMetres), 0};
        for (unsigned j = 0; j < page.count; ++j) {
            auto t = forest.trees[page.first + j];
            auto p = anchor +
                     V3{(t.xy & 65535u) / 512., (t.xy >> 16) / 512., altitude(uint16_t(t.size))};
            double height = ((t.size >> 16) & 255u) / 6., radius = (t.size >> 24) / 32.;
            // branches.glsl scales the two signed XY components by
            // 1.5 and Z by 1.125. Include all yaws and tree models.
            double extent = std::sqrt(2.) * 1.5 * radius;
            addObject(mask, p, extent, extent, 1.125 * height);
        }
    }
    Villages villages;
    villages.place(field);
    for (auto &b : villages.roofs) {
        addObject(mask, b.anchor, b.radius, b.radius, b.radius);
    }
    auto bridges = lanes::bridges(field);
    for (auto &bridge : bridges) {
        double x = 0., y = 0., z = 0.;
        for (auto &vertex : bridge.vertices) {
            x = std::max(x, std::abs(vertex.position.x));
            y = std::max(y, std::abs(vertex.position.y));
            z = std::max(z, vertex.position.z);
        }
        addObject(mask, bridge.origin, x, y, z);
    }
    printf("%zu trees, %zu roofs and %zu bridges\n", forest.trees.size(), villages.roofs.size(),
           bridges.size());
}
} // namespace

int main() try {
    constexpr double radius = 10.;
    double maximum = 0.;
    {
        const auto model = wyvern::build();
        require(!model.vertices.empty(), "Missing aircraft geometry");
        for (auto &v : model.vertices) {
            double d = length(v.point.xyz());
            require(std::isfinite(d), "Invalid aircraft vertex");
            maximum = std::max(maximum, d);
        }
    }
    printf("Largest static vertex radius %.3f m\n", maximum);
    require(maximum < radius, "Review aircraft radius");
    Terrain field;
    const char *olden = "assets/olden.efh";
    field.load({&olden, 1}, 1, atlasCentre(Region::olden));
    // Preserve the original wind surface. The second grid is for
    // conservative maxima only and never feeds interpolation.
    Terrain mask = field;
    scenery(field, mask);
    for (auto &r : routes) {
        if (r.region != Region::olden) {
            continue;
        }
        double low = 1e6, ground = 1e6, corridor = 1e6;
        int runs = 0;
        auto inspect = [&](double epoch, double strength) {
            Flight f(field, r, epoch, strength);
            Sweep box;
            box.add(f.a.location);
            while (f.tick < duration + extra) {
                f.step();
                box.add(f.a.location);
                if (f.tick % batch == 0) {
                    double margin = box.clearance(mask, 50.);
                    ground = std::min(ground, box.clearance(field, 50.));
                    low = std::min(low, margin);
                    if (f.tick <= duration) {
                        corridor = std::min(corridor, margin);
                    }
                    box = {};
                    box.add(f.a.location);
                }
            }
            ++runs;
        };
        for (auto t : epochs) {
            inspect(t, 1.);
        }
        inspect(0., 0.);
        for (int i = 1; i < phases; ++i) {
            inspect(i * phaseSeconds, 1.);
        }
        printf("%-20.*s %d starts DTM %.1f obstacles %.1f incl reserve %.1f after sphere %.1f\n",
               int(r.name.size()), r.name.data(), runs, ground, corridor, low, low - radius);
        require(low >= 60., "Olden scenery clearance too low");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
