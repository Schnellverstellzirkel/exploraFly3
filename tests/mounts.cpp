#include "wyvern.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

namespace {
double edge(V3 p, V3 a, V3 b) {
    V3 span = b - a;
    double t = std::clamp(dot(p - a, span) / std::max(1.e-25, norm2(span)), 0., 1.);
    return norm2(p - a - span * t);
}

double distance2(V3 p, V3 a, V3 b, V3 c) {
    V3 n = cross(b - a, c - a);
    if (norm2(n) > 1.e-25 && dot(n, cross(b - a, p - a)) >= 0 && dot(n, cross(c - b, p - b)) >= 0 &&
        dot(n, cross(a - c, p - c)) >= 0) {
        double height = dot(n, p - a);
        return height * height / norm2(n);
    }
    return std::min({edge(p, a, b), edge(p, b, c), edge(p, c, a)});
}

double hit(V3 p, V3 ray, V3 a, V3 b, V3 c) {
    V3 x = b - a, y = c - a, r = p - a;
    double d = dot(ray, cross(x, y));
    if (std::abs(d) < 1e-12) {
        return 100.;
    }
    double t = -dot(r, cross(x, y)) / d;
    if (t < 0.) {
        return 100.;
    }
    double u = dot(ray, cross(r, y)) / d, v = dot(ray, cross(x, r)) / d;
    return u >= 0 && v >= 0 && u + v <= 1 ? t : 100.;
}

bool check(const Model &m, const char *name, V3 point, V3 dir, double near, bool inside,
           double clear) {
    double closest = 100, along = 100;
    for (unsigned i = 0; i < m.indices.size(); i += 3) {
        // Match Aircraft::opaque and drawTranslucent. The pilot and
        // the final spectacle lens packet are exterior-only. All cabin
        // glazing, gunsights and framing remain part of the near test.
        if (inside && ((i >= m.hull && i < m.pilot) || i >= m.transparent)) {
            continue;
        }
        const auto &v = m.vertices[m.indices[i]];
        V3 a = v.point.xyz(), b = m.vertices[m.indices[i + 1]].point.xyz(),
           c = m.vertices[m.indices[i + 2]].point.xyz();
        closest = std::min(closest, distance2(point, a, b, c));
        if (int(v.point.w) != glass && int(v.point.w) != windscreen && int(v.point.w) != prop) {
            along = std::min(along, hit(point, dir, a, b, c));
        }
    }
    printf("%s · mesh clearance %.3f m · axial opaque hit %.2f m (100 = clear)\n", name,
           std::sqrt(closest), along);
    // Farthest corner of 92° × 60.44° near rectangle.
    double radius =
        near * std::sqrt(1. + std::pow(std::tan(rad(46.)), 2) + std::pow(std::tan(rad(30.22)), 2));
    return closest > radius * radius && along > clear;
}
} // namespace

int main() {
    auto model = build();
    if (!check(model, "Fin", finCamera, orientation(0, rad(-12)).forward, .045, false, 5.)) {
        return 1;
    }
    if (!check(model, "Port", portCamera, orientation(rad(90), rad(8)).forward, .035, false, 5.)) {
        return 2;
    }
    if (!check(model, "Cockpit", eye, orientation(0, rad(-6.5)).forward, .035, true, 2.)) {
        return 3;
    }
}
