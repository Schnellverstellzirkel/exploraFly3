#include "framing.hpp"
#include "loft.hpp"
#include "spectacles.hpp"
#include "empennage.hpp"
#include "fold.hpp"
#include "rigging.hpp"
#include "cooling.hpp"

namespace fly::wyvern {
namespace {
// Stations in metres aft (-y) or ahead (+y) of the flight reference.
// Half width, lower contour, upper contour. The prop shaft defines z=0.
const Loft<25> outline(
    {{{tail, {.015, -.06, .14}},    {-7.05, {.07, -.20, .24}},    {-6.83, {.105, -.35, .44}},
      {-6.1, {.155, -.50, .64}},    {-5.20, {.235, -.58, .700}},  {-4.45, {.31, -.64, .714}},
      {-3.55, {.389, -.71, .822}},  {-2.65, {.48, -.76, .984}},   {-1.58, {.595, -.795, 1.191}},
      {-1.32, {.615, -.80, 1.214}}, {-.81, {.66, -.814, 1.226}},  {-.17, {.708, -.82, 1.22}},
      {.39, {.724, -.827, 1.199}},  {.76, {.74, -.83, 1.185}},    {1.15, {.754, -.834, 1.162}},
      {1.35, {.76, -.837, 1.15}},   {1.88, {.768, -.847, 1.09}},  {2.52, {.769, -.845, 1.012}},
      {3.04, {.761, -.84, .93}},    {3.68, {.747, -.826, .80}},   {3.91, {.733, -.805, .749}},
      {4.005, {.708, -.762, .70}},  {4.042, {.681, -.722, .664}}, {4.056, {.653, -.679, .63}},
      {4.059, {.636, -.652, .62}}}});
// Clear aperture and roof height. The canopy and the opening share the
// same rail even where the surrounding cross-section varies.
const Loft<10> hoodLine({{{-1.58, {0, 1.191, 0}},
                          {-1.32, {.175, 1.32, 0}},
                          {-.81, {.307, 1.547, 0}},
                          {-.17, {.375, 1.748, 0}},
                          {.06, {.385, 1.781, 0}},
                          {.19, {.387, 1.77, 0}},
                          {.39, {.38, 1.682, 0}},
                          {.76, {.272, 1.433, 0}},
                          {1.15, {.145, 1.192, 0}},
                          {1.3, {0, 1.154, 0}}}});

double aperture(double y) {
    if (y <= -1.58 || y >= 1.30) {
        return 0;
    }
    return hoodLine(y).x;
}

V3 railStation(double y) {
    auto d = outline(y);
    double width = aperture(y), s = width / d.x;
    return {width, y, .5 * (d.y + d.z + (d.z - d.y) * std::sqrt(1 - s * s))};
}

} // namespace

V3 hoodPoint(double t, double y) {
    auto a = railPoint(y);
    double ridge = hoodLine(y).y;
    double phi = pi * (t - .5);
    return {a.x * std::sin(phi), y, std::lerp(a.z, ridge, std::cos(phi))};
}

constexpr double bowBase = .394, glassBase = 1.018, pillar = .185;

V3 arch(double t) {
    return hoodPoint(t, bowBase + .012 * std::sin(pi * t));
}

V3 sill(double t) {
    V3 p = railPoint(std::lerp(1.30, glassBase, std::abs(t)));
    p.x = std::copysign(p.x, t);
    return p;
}

V3 frontPane(double u, double v) {
    V3 upper = arch(.5 + pillar * u), lower = sill(u);
    return upper + (lower - upper) * v;
}

V3 railPoint(double y) {
    return railStation(y);
}

// Lateral support for conformal fairings and markings on the elliptical body.
V3 hullSection(double y) {
    return outline(y);
}

double halfHull(double y, double z) {
    V3 d = outline(y);
    double u = (2 * z - d.y - d.z) / (d.z - d.y);
    return d.x * std::sqrt(std::max(0., 1 - u * u));
}

void Builder::fuselage() {
    size_t start = vertices.size();
    patch(body, 64, 96, [](double u, double v) {
        double y = outline.position(v);
        V3 d = outline(y);
        double open = std::asin(aperture(y) / d.x);
        double phi = std::lerp(open, 2 * pi - open, u);
        return V3{std::sin(phi) * d.x, y, .5 * (d.y + d.z + (d.z - d.y) * std::cos(phi))};
    });
    // Chart the paint boundary by local elliptical height. This keeps
    // the dorsal strip continuous as the body narrows towards the fin.
    for (size_t i = start; i < vertices.size(); i++) {
        auto &v = vertices[i];
        V3 d = outline(v.point.y);
        v.param.w = float((2 * v.point.z - d.z - d.y) / (d.z - d.y));
        v.param.x = .68f * std::asin(std::clamp(v.param.w, -1.f, 1.f));
    }
    cooling(*this);
    part = 2;
    rod(spinner, {0, 4.54, 0}, {0, 4.974, 0}, .486, .437, 64);
    part = 0;
    rod(dark, {0, 4.974, 0}, {0, 4.991, 0}, .432, .428, 48);
    part = 1;
    patch(
        spinner, 64, 18,
        [](double u, double v) {
            double theta = u * 2 * pi;
            double r = .437 * std::cos(v * pi * .5);
            return V3{r * std::sin(theta), 4.991 + (nose - 4.991) * std::sin(v * pi * .5),
                      r * std::cos(theta)};
        },
        false, true);
    part = 0;
    // Fixed screen, rubber seal and the separate sliding canopy bow.
    sweep(rail, curve<56>(arch), north, .017, .031, 16, true);
    sweep(dark, curve<56>([](double t) { return hoodPoint(t, arch(t).y - .032); }), north, .015,
          .011, 12, true);
    sweep(paint, curve<56>([](double t) { return hoodPoint(t, arch(t).y - .051); }), north, .013,
          .014, 12, true);
    for (double side : {-1., 1.}) {
        sweep(rail, curve<48>([&](double t) {
                  V3 p = railPoint(std::lerp(-1.58, 1.30, t));
                  p.x *= side;
                  return p;
              }),
              zenith, .018, .014, 12, true);
        sweep(rail, curve<8>([&](double t) { return frontPane(side, t); }), east, .012, .017, 12,
              true);
        sweep(dark, curve<8>([&](double t) { return frontPane(side, t) - east * (side * .016); }),
              east, .010, .004, 10);
    }
}

void Builder::glazing() {
    hoodGlass(*this);
    armourGlass(*this);
    quarterGlass(*this, pillar);
}

Model build() {
    Builder b;
    b.vertices.reserve(147456);
    b.indices.reserve(720896);
    b.fuselage();
    b.wings();
    b.empennage();
    empennage(b);
    fold(b);
    rigging(b, true);
    b.exterior();
    framing(b);
    b.beginRotors = b.indices.size();
    b.rotors();
    b.endRotors = b.indices.size();
    b.crew();
    b.hull = b.indices.size();
    b.aviator();
    b.pilot = b.indices.size();
    b.cockpit();
    b.inside = b.indices.size();
    riggingGlass(b);
    b.glazing();
    b.cockpitGlass();
    b.transparent = b.indices.size();
    spectacles::lenses(b);
    return b;
}
} // namespace fly::wyvern
