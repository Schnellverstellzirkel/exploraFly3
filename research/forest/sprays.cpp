#include "spray.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::branches::detail;

int main() {
    for (int k = 0; k < 2; k++) {
        Spray s;
        s.birchShoot(k);
        V3 lo{}, hi{};
        double area = 0., face = 0., maxErr = 0.;
        for (auto &v : s.vertices) {
            lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)};
            hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)};
            maxErr = std::max(maxErr, std::abs(length(v.normal) - 1.));
        }
        for (unsigned j = 0; j < s.indices.size(); j += 3) {
            auto a = s.vertices[s.indices[j]], b = s.vertices[s.indices[j + 1]],
                 c = s.vertices[s.indices[j + 2]];
            V3 n = cross(b.p - a.p, c.p - a.p);
            if (!(dot(a.normal + b.normal + c.normal, n) > 1.e-6)) {
                printf("triangle %u wrong way round\n", j / 3);
                return 1;
            }
            if (a.light > 0.) {
                area += length(n) * .5;
                face += std::abs(n.z) * .5;
            }
        }
        printf("%d %zu triangles, leaf area %.1f cm^2, head-on %.1f cm^2, box [%.2f %.2f %.2f] "
               "[%.2f %.2f %.2f], max normal error %.2g\n",
               k, s.indices.size() / 3, area * .01, face * .01, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z,
               maxErr);
        if (maxErr > 1.e-9) {
            return 1;
        }
    }
}
