#include "rigging.hpp"
#include "foil.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace fly::wyvern;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void inspect(const Model &m) {
    int bad = 0;
    uint32_t first = 1;
    std::array<double, 9> surface{};
    std::array<V3, 9> centroid{};
    std::array<V3, 9> projected{};
    double minY = 0;
    require(m.indices.size() % 3 == 0, "Truncated index buffer");
    for (size_t i = 0; i < m.indices.size(); i += 3) {
        auto get = [&](size_t j) -> const Vertex & {
            auto k = m.indices.at(i + j);
            require(k >= first, "Triangle references pre-existing geometry");
            return m.vertices.at(k);
        };
        const auto &a = get(0), &b = get(1), &c = get(2);
        V3 n = .5 * cross(b.point.xyz() - a.point.xyz(), c.point.xyz() - a.point.xyz());
        require(norm2(n) > 1.e-20, "Collapsed triangle");
        if (!(dot(n, a.normal.xyz() + b.normal.xyz() + c.normal.xyz()) > 0)) {
            if (bad++ < 10) {
                printf("Incorrect winding at %.6f %.6f %.6f tag %.0f-%.0f\n", a.point.x, a.point.y,
                       a.point.z, a.point.w, a.param.w);
            }
        }
        for (const auto *v : {&a, &b, &c}) {
            require(std::abs(norm2(v->normal.xyz()) - 1) < 1e-5, "Non-unit normal");
            require(v->point.w == a.point.w && v->param.w == a.param.w && v->param.z == a.param.z,
                    "Material or motion changes inside a primitive");
            require(v->normal.w >= 0 && v->normal.w <= 1, "Invalid vertex occlusion");
            require(v->param.z == 0, "Unexpected motion");
            require(v->point.y > tail - 1e-5 && std::abs(v->point.x) < span * .5 &&
                        norm2(v->point.xyz()) < 60.,
                    "Fitting outside aircraft envelope");
            minY = std::min(minY, double(v->point.y));
        }
        if (a.point.w == float(beacon)) {
            unsigned k = unsigned(int(a.param.w) + 1);
            double area = fly::length(n);
            surface.at(k) += area;
            centroid[k] += area / 3. * (a.point.xyz() + b.point.xyz() + c.point.xyz());
            projected[k] += V3{std::max(0., std::copysign(1., a.point.x) * n.x), std::max(0., n.y),
                               std::max(0., -n.y)};
        }
    }
    printf("Aft limit %.5f m, %d inconsistent normals\n", minY, bad);
    require(!bad, "Winding disagrees with shading normals");
    for (auto k : {0, 2, 3, 4, 5, 6, 7, 8}) {
        require(surface[k] > .0001, "Missing optical surface");
        V3 p = centroid[k] / surface[k];
        printf("Lens %+2d at %+6.3f %+6.3f %+6.3f m, area %6.2f cm², projected (out/fwd/aft) "
               "%.2f/%.2f/%.2f cm²\n",
               k - 1, p.x, p.y, p.z, surface[k] * 1e4, projected[k].x * 1e4, projected[k].y * 1e4,
               projected[k].z * 1e4);
    }
    require(centroid[0].x / surface[0] < -6.3 && centroid[2].x / surface[2] > 6.3,
            "Port/starboard position lights swapped");
    require(std::abs(surface[0] - surface[2]) < 1e-8, "Unequal wingtip lights");
}

void seals(const Model &m) {
    auto has = [&](V3 p, Finish mat) {
        return std::any_of(m.vertices.begin() + 1, m.vertices.end(), [&](const Vertex &v) {
            return v.point.w == float(mat) && norm2(v.point.xyz() - p) < 1e-12;
        });
    };
    int lip = 0, border = 0, caps = 0;
    for (const auto &v : m.vertices) {
        V3 p = v.point.xyz();
        if (v.point.w == float(beacon) && std::abs(v.param.w) == 1) {
            // Search from the upper and lower trailing edges independently
            // of the wing cover chart. Check every sample of both covers.
            double side = std::copysign(1., p.x);
            auto foil = wingSection(p.x);
            auto front = foil.point(p.x, .5);
            if (p.y < front.y) {
                double d = p.z < front.z ? 1 : -1;
                double left = 0, right = .5;
                for (int j = 0; j < 20; ++j) {
                    double t = .5 * (left + right);
                    if (foil.point(p.x, .5 + d * t).y > p.y) {
                        left = t;
                    } else {
                        right = t;
                    }
                }
                V3 skin = foil.point(p.x, .5 + d * left);
                require((skin.z - p.z) * d > 0., "Lens disappears under wing surface");
            }
            require(side == v.param.w, "Navigation cover on wrong side");
            border += has(p, dark);
        }
        if (v.point.w == float(steel) && p.x < -4.7 && has(p, dark)) {
            ++lip;
            require(std::abs(std::hypot(v.param.x, v.param.y) - .0045) < 1e-7,
                    "Pressure probe bore radius");
            V3 bottom{-4.76, p.y - .036, p.z - v.param.y};
            require(has(bottom, dark), "Missing pressure bore end");
        }
        if (v.point.w == float(paint) && v.param.w == 0 && p.y < -3.2 && p.y > -4.25 &&
            std::abs(p.x) < .16 && p.z < -.4) {
            V3 h = hullSection(p.y);
            double c = (2 * (p.z + .003) - h.z - h.y) / (h.z - h.y), s = p.x / h.x;
            require(std::abs(c * c + s * s - 1.) < .005, "F24 blanking plate lifts off fuselage");
            ++caps;
        }
    }
    require(lip == 10, "Pressure tube and recessed bore do not meet");
    require(border == 56, "Navigation cover and gasket do not meet");
    require(caps > 100, "Missing F24 camera covers");
    V3 p{0, -2.665, hullSection(-2.665).z};
    require(has(p + .58 * unit({0, -.215, 1}), paint), "Missing whip tip");
}

void timing(Builder &b) {
    constexpr int count = 1024;
    std::array<double, count> us{};
    for (int i = -24; i < count; ++i) {
        b.vertices.resize(1);
        b.indices.clear();
        auto a = std::chrono::steady_clock::now();
        rigging(b);
        auto d = std::chrono::steady_clock::now() - a;
        if (i >= 0) {
            us[i] = std::chrono::duration<double, std::micro>(d).count();
        }
    }
    std::sort(us.begin(), us.end());
    printf("One-time creation in existing vectors median/p95/p99 %.2f/%.2f/%.2f µs\n",
           us[count / 2], us[95 * count / 100], us[99 * count / 100]);
}
} // namespace

int main(int argc, char **) try {
    Builder b;
    b.part = 42;
    b.detail = 37;
    b.occlusion = .125;
    b.vertices.reserve(2601);
    b.indices.reserve(12000);
    b.vertices.push_back({});
    rigging(b);
    printf("%zu vertices, %zu triangles, %zu bytes\n", b.vertices.size() - 1, b.indices.size() / 3,
           (b.vertices.size() - 1) * sizeof(Vertex) + b.indices.size() * sizeof(uint32_t));
    require(b.part == 42 && b.detail == 37 && b.occlusion == .125, "Leaked builder state");
    inspect(b);
    seals(b);
    require(b.vertices.size() <= 2601 && b.indices.size() <= 12000, "Exceeded detail budget");
    if (argc > 1) {
        timing(b);
    }
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "Rigging geometry failed: %s\n", e.what());
    return 1;
}
