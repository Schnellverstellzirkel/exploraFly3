// Offline measurement only. The neutral cockpit omits the pilot head and glass.
// Define PANEL_ONLY to exclude adjacent cockpit assemblies.
#ifdef PANEL_SOURCE
#include PANEL_SOURCE
#else
// Other offline labs link the regular engine/cockpit.o.
#include "cockpit.hpp"
#endif
#include "framing.hpp"
#include "eyewear.hpp"
#include "triangles.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace fly::wyvern {
#ifdef PANEL_ONLY
void controls(Builder &) {
}

void cockpitframe(Builder &) {
}

void seatInterior(Builder &) {
}

void sights(Builder &) {
}

void sightsGlass(Builder &) {
}
#endif

namespace {
const char *name(int id) {
#define MATCH(x)                                                                                   \
    case x:                                                                                        \
        return #x
    switch (id) {
        MATCH(airspeed);
        MATCH(horizonBall);
        MATCH(variometer);
        MATCH(altimeter);
        MATCH(compassCard);
        MATCH(turnSlip);
        MATCH(mach);
        MATCH(radioHeight);
        MATCH(contactHeight);
        MATCH(undercarriage);
        MATCH(flapPosition);
        MATCH(trimPosition);
        MATCH(engineSpeed);
        MATCH(jetTemperature);
        MATCH(torque);
        MATCH(fuelPressure);
        MATCH(oilTemperature);
        MATCH(oilPressure);
        MATCH(fuelBody);
        MATCH(fuelInner);
        MATCH(fuelOuter);
        MATCH(pneumatic);
        MATCH(oxygen);
        MATCH(standby);
    }
#undef MATCH
    return nullptr;
}

} // namespace
} // namespace fly::wyvern

int main(int argc, char **argv) {
    using namespace fly;
    using namespace fly::wyvern;
    // The historical comparison eye stays fixed. The glasses and panned
    // views use the same head pivot and entrance pupil as the runtime.
    bool glasses = argc == 2 && std::string_view(argv[1]) == "--glasses";
    bool aim = argc == 2 && std::string_view(argv[1]) == "--aim";
    if (argc != 1 && !glasses && !aim) {
        return EXIT_FAILURE;
    }
    auto viewpoint = [&](V3 centre) {
        const double vertical = eyewear::field(16. / 9.);
        auto camera = eyewear::view({}, vertical);
        if (!aim) {
            return glasses ? camera.eye - Point{} : V3{0, -.17, 1.52};
        }
        // Rotating the head shifts the entrance pupil. Iterate azimuth and
        // elevation until this centre is on the physical view's optical axis.
        for (int i = 0; i < 15; ++i) {
            V3 q = centre - (camera.eye - Point{});
            double pan = std::atan2(q.x, q.y);
            double tilt = std::atan2(q.z, std::hypot(q.x, q.y)) - mount(Mount::cockpit).pitch;
            camera = eyewear::view({}, vertical, pan, tilt);
        }
        V3 from = camera.eye - Point{};
        assert(norm2(unit(centre - from) - camera.axes.forward) < 1e-14);
        return from;
    };
    Builder builder;
#ifndef PANEL_ONLY
    framing(builder);
    builder.crew();
#endif
    builder.cockpit();
    Tree scene(builder);
    std::puts("id,x_m,y_m,z_m,nx,ny,nz,glass_m,blocked_centre,visible_core,visible_legend,"
              "eye_x,eye_y,eye_z");
    int count = 0;
    bool clear = true;
    for (size_t i = 0; i + 1 < builder.vertices.size(); ++i) {
        const Vertex &v = builder.vertices[i];
        bool rectangular = int(v.param.w) == standby;
        float anchor = rectangular ? 0.f : .5f;
        if (v.point.w != float(dial) || v.param.x != anchor || v.param.y != anchor) {
            continue;
        }
        const char *id = name(int(v.param.w));
        if (!id) {
            continue;
        }
        V3 c = v.point.xyz(), n = v.normal.xyz();
        V3 r = builder.vertices[i + 1].point.xyz() - c;
        V3 u = cross(n, r);
        if (rectangular) {
            if (i + 3 >= builder.vertices.size()) {
                return EXIT_FAILURE;
            }
            r = r * .5;
            u = (builder.vertices[i + 2].point.xyz() - c) * .5;
            c = c + r + u;
            if (norm2(c + r + u - builder.vertices[i + 3].point.xyz()) > 1.e-12) {
                return EXIT_FAILURE;
            }
        }
        if (!(fly::length(r) > .005 && fly::length(r) < .1 && std::abs(dot(n, r)) < 1e-6)) {
            return EXIT_FAILURE;
        }
        V3 from = viewpoint(c);
        auto visible = [&](double f) {
            int free = 0;
            constexpr int samples = 32;
            for (int j = 0; j < samples; ++j) {
                double a = 2 * pi * j / samples;
                double x = std::cos(a), y = std::sin(a);
                double scale = rectangular ? std::max(std::abs(x), std::abs(y)) : 1.;
                int hit = scene.firstBlocker(from, c + (r * x + u * y) * (f / scale));
                if (hit < 0) {
                    ++free;
                } else {
                    std::fprintf(stderr, "%s ring %.2f sample %d obstructed by finish %d\n", id, f,
                                 j, hit);
                }
            }
            return double(free) / samples;
        };
        int centre = scene.firstBlocker(from, c);
        double core = visible(.5), legend = visible(.79);
        clear &= core == 1 && legend == 1 &&
                 (centre < 0 || (int(v.param.w) == undercarriage && centre == rocker));
        std::printf("%s,%.8f,%.8f,%.8f,%.7f,%.7f,%.7f,%.7f,%d,%.5f,%.5f,%.6f,%.6f,%.6f\n", id, c.x,
                    c.y, c.z, n.x, n.y, n.z, fly::length(r), centre, core, legend, from.x, from.y,
                    from.z);
        ++count;
    }
#ifdef PANEL_SOURCE
    // Sample forward-panel quads, including transparent glyph margins.
    Builder labels;
    blindPanel(labels);
    for (int side : {-1, 1}) {
        sidePanel(labels, side);
        lowerPanel(labels, side);
    }
    coaming(labels);
    int glyphs = 0, hidden = 0;
    for (size_t i = 0; i + 3 < labels.vertices.size();) {
        auto &v = labels.vertices[i];
        if (v.point.w != float(placard) || v.param.x != 0.f || v.param.y != 0.f) {
            ++i;
            continue;
        }
        auto p = v.point.xyz();
        auto r = labels.vertices[i + 1].point.xyz() - p, u = labels.vertices[i + 2].point.xyz() - p;
        if (norm2(p + r + u - labels.vertices[i + 3].point.xyz()) > 1e-12) {
            return EXIT_FAILURE;
        }
        V3 from = viewpoint(p + (r + u) * .5);
        int occluded = 0, finish = -1;
        for (int x = 0; x < 3; ++x) {
            for (int y = 0; y < 5; ++y) {
                int hit = scene.firstBlocker(from, p + r * ((x + .5) / 3) + u * ((y + .5) / 5));
                if (hit >= 0) {
                    ++occluded;
                    finish = hit;
                }
            }
        }
        if (occluded > 0) {
            std::fprintf(stderr, "glyph %c at %.4f,%.4f,%.4f blocked %d/15 by %d\n", int(v.param.w),
                         p.x, p.y, p.z, occluded, finish);
        }
        ++glyphs;
        hidden += occluded;
        i += 4;
    }
    std::fprintf(stderr, "%s eye: %d windows, %d/%d legend probes obstructed\n",
                 aim       ? "Panned"
                 : glasses ? "Glasses"
                           : "Central",
                 count, hidden, 15 * glyphs);
    clear &= glyphs > 0 && !hidden;
#endif
    return count == 24 && clear ? EXIT_SUCCESS : EXIT_FAILURE;
}
