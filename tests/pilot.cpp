#include "loft.hpp"
#include <chrono>
#include <cstdio>

int main() {
    using namespace fly;
    using namespace fly::wyvern;
    Builder b;
    auto start = std::chrono::steady_clock::now();
    b.aviator();
    size_t exterior = b.indices.size();
    b.crew();
    double ms =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1e3;
    unsigned bad = 0;
    std::array<std::vector<double>, 4> angles;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto &v = b.vertices.at(b.indices[i]), &s = b.vertices.at(b.indices[i + 1]),
             &t = b.vertices.at(b.indices[i + 2]);
        auto n = cross(s.point.xyz() - v.point.xyz(), t.point.xyz() - v.point.xyz());
        int kit = int(v.param.w);
        if (v.point.w == float(clothing) && (kit == 0 || (kit >= 11 && kit <= 13)) &&
            norm2(n) > 1e-20) {
            n = unit(n);
            for (auto *corner : {&v, &s, &t}) {
                angles[kit == 0 ? 0 : kit - 10].push_back(
                    (180. / pi) * std::acos(std::clamp(dot(n, corner->normal.xyz()), -1., 1.)));
            }
        }
        if (norm2(n) > 1e-20 && dot(n, v.normal.xyz() + s.normal.xyz() + t.normal.xyz()) < 0.) {
            if (bad++ < 8) {
                std::printf(
                    "Inverted part %.0f material %.0f type %.0f xyz %.4f %.4f %.4f uv %.3f %.3f\n",
                    v.param.z, v.point.w, v.param.w, v.point.x, v.point.y, v.point.z, v.param.x,
                    v.param.y);
            }
        }
    }
    V3 lo{9, 9, 9}, hi{-9, -9, -9};
    double brow = 1.;
    for (auto &v : b.vertices) {
        auto p = v.point.xyz();
        if (!(std::abs(norm2(v.normal.xyz()) - 1) < 1e-5 && norm2(p) < 4.)) {
            return 1;
        }
        if (v.point.w == float(helmet)) {
            p = p - eye;
            if (std::abs(p.x) < .001 && p.y > 0) {
                brow = std::min(brow, p.z);
            }
            lo = {std::min(p.x, lo.x), std::min(p.y, lo.y), std::min(p.z, lo.z)};
            hi = {std::max(p.x, hi.x), std::max(p.y, hi.y), std::max(p.z, hi.z)};
        }
    }
    double pixelsPerM = 146 / .064;
    std::printf("Aviator · %zu vertices · %zu/%zu exterior/interior triangles · %zu bytes · %.2f "
                "ms build · %u inverted\n",
                b.vertices.size(), exterior / 3, (b.indices.size() - exterior) / 3,
                b.vertices.size() * sizeof(Vertex) + b.indices.size() * 4, ms, bad);
    std::printf("Shell · %.1f × %.1f × %.1f mm · brow and crown %.1f / %.1f px above eyes · width "
                "%.1f px\n",
                1000 * (hi.x - lo.x), 1000 * (hi.y - lo.y), 1000 * (hi.z - lo.z), brow * pixelsPerM,
                hi.z * pixelsPerM, (hi.x - lo.x) * pixelsPerM);
    if (!(std::abs((hi.x - lo.x) * pixelsPerM - 524) < 20 &&
          std::abs(hi.z * pixelsPerM - 338) < 20 && std::abs(brow * pixelsPerM - 78) < 20)) {
        return 2;
    }
    for (size_t i = 0; i < angles.size(); ++i) {
        auto &a = angles[i];
        if (a.empty()) {
            return 4;
        }
        std::sort(a.begin(), a.end());
        double p95 = a[a.size() * 95 / 100];
        std::printf(
            "Cloth %zu · geometric to vertex normal angle · p50 %.1f° p95 %.1f° max %.1f°\n", i,
            a[a.size() / 2], p95, a.back());
        if (!(p95 < 30. && a.back() < 90.)) {
            return 5;
        }
    }
    return bad ? 3 : 0;
}
