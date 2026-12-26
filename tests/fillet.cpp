#include "hinges.hpp"
#include <cstdio>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct Face {
    V3 p, qa, qb;
    double inverse, minX, maxX;

    Face(V3 a, V3 b, V3 c)
        : p(a), qa(b - a), qb(c - a), inverse(1. / cross(qa, qb).z),
          minX(std::min({a.x, b.x, c.x})), maxX(std::max({a.x, b.x, c.x})) {}

    bool covers(double x, double y) const {
        if (x < minX || x > maxX) {
            return false;
        }
        V3 t{x - p.x, y - p.y, 0.};
        double u = cross(t, qb).z * inverse, v = cross(qa, t).z * inverse;
        return u >= 0. && v >= 0. && u + v <= 1.;
    }

    // Minimum chord coordinate of this face at fixed span station x.
    double trailing(double x) const {
        if (x < minX || x > maxX) {
            return 10.;
        }
        auto cut = [&](V3 a, V3 b) {
            double t = (x - a.x) / (b.x - a.x);
            return (t >= 0. && t <= 1.) ? std::lerp(a.y, b.y, t) : 10.;
        };
        return std::min({cut(p, p + qa), cut(p, p + qb), cut(p + qa, p + qb)});
    }
};
} // namespace

int main() {
    Builder b;
    b.wings();
    std::vector<Face> mesh;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto at = [&](int j) { return b.vertices[b.indices[i + j]].point.xyz(); };
        mesh.emplace_back(at(0), at(1), at(2));
    }
    int missing = 0, duplicate = 0, total = 0;
    for (int j = 0; j < 181; ++j) {
        double x = .10 + 1.23 * (j + .317) / 181.;
        auto s = wingSection(x);
        std::vector<Face> band;
        for (auto f : mesh) {
            if (f.minX <= x && f.maxX >= x) {
                band.push_back(f);
            }
        }
        for (int i = 0; i < 231; ++i) {
            double y = std::lerp(s.leading, s.trailing, (i + .469) / 231.);
            int count = 0;
            for (auto &f : band) {
                count += f.covers(x, y);
            }
            ++total;
            missing += count < 2;
            duplicate += count > 2;
        }
    }
    // Approximate profile measurements from the published four-view.
    const std::pair<double, double> measured[] = {
        {.52, -2.46}, {.65, -2.05}, {.82, -1.78}, {1.04, -1.51}};
    double ss = 0.;
    for (auto [x, expected] : measured) {
        double trailing = 10.;
        for (auto &f : mesh) {
            trailing = std::min(trailing, f.trailing(x));
        }
        ss += (trailing - expected) * (trailing - expected);
        std::printf("x %.2f m · expected %.3f m · model %.3f m\n", x, expected, trailing);
    }
    double rms = std::sqrt(ss / std::size(measured));
    std::printf("Wing root · %zu vertices · %zu triangles · %d vertical rays · %d missing, %d "
                "overlapped · shape RMS %.4f m\n",
                b.vertices.size(), mesh.size(), total, missing, duplicate, rms);
    return missing || duplicate || rms > .055;
}
