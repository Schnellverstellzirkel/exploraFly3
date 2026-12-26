#include "trace.hpp"
#include "../../shaders/cockpit_lamps.inc"
#include <cstdio>

namespace {
struct Lamp {
    V3 base, aim;

    double factor(V3 p, V3 n) const {
        V3 d = base - p;
        double r = fly::length(d);
        V3 u = d / r;
        double l = std::max(0., dot(unit(base - aim), u));
        return std::max(0., dot(u, n)) * l * l / (r * r + .0004);
    }

    bool clear(const Trace &trace, V3 p) const {
        V3 d = base - p;
        double l = fly::length(d);
        auto h = trace.first(p, d / l);
        return h.distance >= l - .002;
    }
};
} // namespace

int main(int argc, char **argv) {
    Model m = build();
    Trace trace(m);
    puts("id,x,y,z,brow,browVisible,shelf,shelfVisible,uv,uvVisible");
    for (auto &v : m.vertices) {
        if (int(v.point.w) != dial || v.param.x != .5f || v.param.y != .5f) {
            continue;
        }
        V3 p = v.point.xyz() + v.normal.xyz() * .0001;
        V3 n = v.normal.xyz();
        printf("%d,%.4f,%.4f,%.4f", int(v.param.w), p.x, p.y, p.z);
        for (int i = 0; i < 3; ++i) {
            double total = 0., direct = 0.;
            for (double s : {-1., 1.}) {
                const Lamp sources[] = {{{WYVERN_BROW(s)}, {WYVERN_BROW_TARGET(s)}},
                                        {{WYVERN_SHELF(s)}, {WYVERN_SHELF_TARGET(s)}},
                                        {{WYVERN_ARCH(s)}, {WYVERN_ARCH_TARGET(s)}}};
                auto lamp = sources[i];
                if (i == 0 && argc > 1) {
                    lamp.base.y += std::atof(argv[1]) * .001;
                }
                if (i == 1 && argc > 2) {
                    lamp.base.y += std::atof(argv[2]) * .001;
                }
                if (i == 2 && argc > 3) {
                    lamp.base.y += std::atof(argv[3]) * .001;
                }
                double k = lamp.factor(p, n);
                total += k;
                direct += k * lamp.clear(trace, p);
            }
            printf(",%.3f,%.3f", total, direct);
        }
        puts("");
    }
}
