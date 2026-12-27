#include "spray.hpp"
#include <cstdio>
#include <span>
using namespace fly;
using namespace fly::branches::detail;

int main() {
    auto trees = fly::branches::build();
    size_t maxSockets = 0;
    for (auto &species : trees.clusters) {
        for (auto span : species) {
            maxSockets = std::max(maxSockets, size_t(span.count));
            for (auto socket : std::span(trees.sockets).subspan(span.start, span.count)) {
                unsigned a = socket.vertex, b = a + socket.count;
                if ((socket.count != 4 && socket.count != 6) || b > trees.vertices.size() ||
                    (socket.tile & 3) >= 2 || socket.tile > 9) {
                    return 1;
                }
                for (unsigned i = a; i < b; ++i) {
                    auto v = trees.vertices[i];
                    unsigned cell = (v.uv >> 30) * 4 + ((v.uv >> 14) & 3);
                    if (int8_t(v.normalTint >> 24) < 0 || cell != socket.tile) {
                        return 1;
                    }
                }
            }
        }
    }
    printf("%zu terminals, peak %zu per tree\n", trees.sockets.size(), maxSockets);
    if (maxSockets > 4096 || !maxSockets) {
        return 1;
    }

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
