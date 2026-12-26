#include "wyvern.hpp"
#include <cstdio>
#include <chrono>
using namespace fly;

int main() {
    auto start = std::chrono::steady_clock::now();
    auto mesh = wyvern::build();
    double ms =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1e3;
    V3 lo{9, 9, 9}, hi{-9, -9, -9};
    int bad = 0, total = 0, invalid = 0;
    for (auto &v : mesh.vertices) {
        auto p = v.point.xyz();
        if (!(std::abs(norm2(v.normal.xyz()) - 1) < 1e-5 && norm2(p) < 150)) {
            if (++invalid <= 6) {
                printf("Invalid vertex · material %.0f · part %.1f · xyz %.5f %.5f %.5f · "
                       "normal %.6f %.6f %.6f · length² %.6f\n",
                       v.point.w, v.param.z, p.x, p.y, p.z, v.normal.x, v.normal.y, v.normal.z,
                       norm2(v.normal.xyz()));
            }
        }
        lo = {std::min(p.x, lo.x), std::min(p.y, lo.y), std::min(p.z, lo.z)};
        hi = {std::max(p.x, hi.x), std::max(p.y, hi.y), std::max(p.z, hi.z)};
    }
    for (unsigned i = 0; i < mesh.indices.size(); i += 3) {
        auto &a = mesh.vertices.at(mesh.indices.at(i));
        auto &b = mesh.vertices.at(mesh.indices.at(i + 1));
        auto &c = mesh.vertices.at(mesh.indices.at(i + 2));
        auto n = cross(b.point.xyz() - a.point.xyz(), c.point.xyz() - a.point.xyz());
        if (norm2(n) < 1e-20) {
            continue;
        }
        total++;
        if (dot(n, a.normal.xyz() + b.normal.xyz() + c.normal.xyz()) < 0.) {
            bad++;
            if (bad < 6) {
                printf("part %.0f at %.5f %.5f %.5f uv %.3f %.3f\n", a.point.w, a.point.x,
                       a.point.y, a.point.z, a.param.x, a.param.y);
            }
        }
    }
    printf("Wyvern · %.3f × %.3f × %.3f m · %zu vertices · %d triangles · %d inconsistent normals "
           "· %.2f ms build\n",
           hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, mesh.vertices.size(), total, bad, ms);
    if (invalid) {
        printf("%d invalid vertices\n", invalid);
        return 1;
    }
    if (std::abs(hi.y - lo.y - wyvern::length) > 1e-4) {
        return 2;
    }
    return bad ? 3 : 0;
}
