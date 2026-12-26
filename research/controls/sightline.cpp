#include "cockpit.hpp"
#include "eyewear.hpp"
#include "rotation.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

namespace {
struct Layout {
    double panelY, panelZ, stickY, stickZ;
};

struct Glass {
    double x, y, r;
};

constexpr Glass gauges[]{{-.099, .089, .042},  {0, .089, .044},  {.099, .089, .042},
                         {-.097, -.004, .034}, {0, -.011, .046}, {.096, -.001, .042}};

struct Disk {
    static constexpr int radius = 96, n = 2 * radius;
    using Mask = std::array<unsigned char, n * n>;
    Mask hit{};
    V3 centre, origin;
    Axes frame = orientation(0, rad(-18));
    double scale;

    Disk(Layout l, Glass g, V3 from) : origin(from) {
        centre = V3{0, .553 + .001 * l.panelY, 1.052 + .001 * l.panelZ} +
                 frame.world({g.x, -.176 * g.r, g.y});
        scale = radius / (.82 * g.r);
    }

    V3 project(V3 p) const {
        V3 ray = p - origin;
        double t = dot(centre - origin, frame.forward) / dot(ray, frame.forward);
        V3 q = frame.local(origin + ray * t - centre) * scale;
        return {q.x + radius - .5, q.z + radius - .5, 0};
    }

    void draw(V3 a, V3 b, V3 c) {
        int x0 = std::max(0, int(std::ceil(std::min({a.x, b.x, c.x}))));
        int x1 = std::min(n - 1, int(std::floor(std::max({a.x, b.x, c.x}))));
        int y0 = std::max(0, int(std::ceil(std::min({a.y, b.y, c.y}))));
        int y1 = std::min(n - 1, int(std::floor(std::max({a.y, b.y, c.y}))));
        if (x0 > x1 || y0 > y1) {
            return;
        }
        V3 u = b - a, v = c - a;
        double d = cross(u, v).z;
        if (std::abs(d) < 1e-8) {
            return;
        }
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                V3 q{double(x) - a.x, double(y) - a.y, 0};
                double h = cross(u, q).z / d;
                double k = cross(q, v).z / d;
                if (h >= 0 && k >= 0 && h + k <= 1) {
                    hit[x + n * y] = 1;
                }
            }
        }
    }

    double cover(bool upperOnly = false) const {
        int blocked = 0, total = 0;
        for (int y = upperOnly ? radius : 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                double u = x + .5 - radius, v = y + .5 - radius;
                if (u * u + v * v <= radius * radius) {
                    ++total;
                    blocked += hit[x + n * y];
                }
            }
        }
        return blocked * 100. / total;
    }
};

struct Occlusion {
    double blocked[6]{};
    double upper{};

    Occlusion(const Builder &b, Layout l, double pitch, double roll, V3 eyePosition) {
        V3 axis{.068 * pitch, .072 * roll, 0};
        auto rot = spin(unit(axis) * std::asin(fly::length(axis) / .6));
        V3 pivot{0, .145, .497}, shift{0, l.stickY * .001, l.stickZ * .001};
        std::vector<V3> p(b.vertices.size());
        for (size_t j = 0; j < b.vertices.size(); ++j) {
            p[j] = pivot + shift + rot * (b.vertices[j].point.xyz() - pivot);
        }
        std::vector<V3> projected(b.vertices.size());
        for (size_t j = 0; j < std::size(gauges); ++j) {
            Disk dial(l, gauges[j], eyePosition);
            for (size_t i = 0; i < p.size(); ++i) {
                projected[i] = dial.project(p[i]);
            }
            for (size_t i = 0; i < b.indices.size(); i += 3) {
                dial.draw(projected[b.indices[i]], projected[b.indices[i + 1]],
                          projected[b.indices[i + 2]]);
            }
            blocked[j] = dial.cover();
            if (j == 4) {
                upper = dial.cover(true);
            }
        }
    }
};
} // namespace

int main() {
    Builder all, b;
    controls(all);
    all.crew();
    // Only the moving stick and rigidly attached glove vertices can
    // intercept central glass. Keep all triangles with those tags.
    std::vector<uint32_t> remap(all.vertices.size(), UINT32_MAX);
    for (size_t i = 0; i < all.indices.size(); i += 3) {
        uint32_t first = all.indices[i];
        float tag = all.vertices[first].param.z;
        if (tag != 3 && tag != 7.5f) {
            continue;
        }
        if (all.vertices[all.indices[i + 1]].param.z != tag ||
            all.vertices[all.indices[i + 2]].param.z != tag) {
            continue;
        }
        for (int k = 0; k < 3; ++k) {
            uint32_t vertex = all.indices[i + k];
            if (remap[vertex] == UINT32_MAX) {
                remap[vertex] = b.vertices.size();
                b.vertices.push_back(all.vertices[vertex]);
            }
            b.indices.push_back(remap[vertex]);
        }
    }
    if (b.indices.empty()) {
        return 1;
    }
    bool obscured = false;
    auto corner = [](double pan, double tilt) {
        return eyewear::view(AirView{}, eyewear::field(16. / 9), rad(pan), rad(tilt)).eye - Point{};
    };
    for (V3 eyePosition : {eye, corner(0, 0), corner(0, -25), corner(-15, -28), corner(15, -28)}) {
        std::printf("Eye %.3f %.3f %.3f. Displacements in mm. Coverage in percent.\n",
                    eyePosition.x, eyePosition.y, eyePosition.z);
        for (Layout l : {Layout{0, 0, 0, 0}, Layout{-55, -70, 28, 30}, Layout{-55, -70, 15, 0}}) {
            std::printf("BFP %.0f %.0f stick %.0f %.0f", l.panelY, l.panelZ, l.stickY, l.stickZ);
            for (double pitch : {0., -1.}) {
                Occlusion neutral(b, l, pitch, 0., eyePosition);
                double worst = 0, horizon = 0, other = 0, upper = 0.;
                for (int i = -4; i <= 4; ++i) {
                    Occlusion o(b, l, pitch, i * .25, eyePosition);
                    worst = std::max(worst, o.blocked[4]);
                    horizon = std::max(horizon, o.blocked[1]);
                    upper = std::max(upper, o.upper);
                    other =
                        std::max({other, o.blocked[0], o.blocked[2], o.blocked[3], o.blocked[5]});
                }
                std::printf(" | pitch %.0f compass %.1f (upper %.1f), max %.1f (upper %.1f), "
                            "horizon %.1f rest %.1f",
                            pitch, neutral.blocked[4], neutral.upper, worst, upper, horizon, other);
                if (!l.panelZ && std::max({worst, horizon, other}) > 0) {
                    obscured = true;
                }
            }
            std::puts("");
        }
    }
    return obscured ? 1 : 0;
}
