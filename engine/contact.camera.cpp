#include "contact.bounds.hpp"
#include "contact.cliff.ray.hpp"
#include "contact.detail.hpp"
#include "shoreflora_contact.hpp"

namespace fly {
namespace {
// One ordered sequence of crossings with parallel edges of the terrain
// lattice. The interval ends at t = 1, which is always tested separately.
struct Edges {
    double next = 1., step = 1.;

    Edges(double p, double d) {
        if (d != 0.) {
            double index = d > 0. ? std::floor(p / contact::spacing) + 1.
                                  : std::ceil(p / contact::spacing) - 1.;
            next = (index * contact::spacing - p) / d;
            step = contact::spacing / std::abs(d);
        }
    }

    void advance(double t) {
        if (next == t) {
            next += step;
        }
    }
};

// For callers constrained to an upward-only correction, intersect each
// upward face with the horizontal projection of the sight line. The lift
// is affine in 1/t and reaches its maximum at one of the two ends.
struct Skyline {
    V3 target, eye;
    double start, margin, lift;

    bool accept(contact::Bounds b) const {
        contact::Interval t;
        V3 d = eye - target;
        return b.high.z + margin > std::min(start, eye.z + lift) &&
               t.clip(b.low.x - target.x, -d.x) && t.clip(target.x - b.high.x, d.x) &&
               t.clip(b.low.y - target.y, -d.y) && t.clip(target.y - b.high.y, d.y);
    }
    bool begin(contact::Bounds b) const { return accept(b); }

    void face(contact::Triangle f) {
        auto n = cross(f.b - f.a, f.c - f.a);
        if (n.z <= 1.e-15) {
            return;
        }
        contact::Interval t;
        auto d = eye - target;
        d.z = 0.;
        auto clip = [&](V3 a, V3 b) {
            auto out = cross(b - a, zenith);
            return t.clip(dot(out, target - a), dot(out, d));
        };
        if (clip(f.a, f.b) && clip(f.b, f.c) && clip(f.c, f.a)) {
            double h = dot(n, f.a - target) / n.z + target.z + margin - start;
            double slope = -dot(n, d) / n.z;
            for (double u : {t.low, t.high}) {
                if (u > 0.) {
                    lift = std::max(lift, h / u + slope + start - eye.z);
                }
            }
        }
    }
};

double cliffCamera(const Terrain &field, ContactSurface surface, V3 a, V3 b, double margin,
                   double previous, Point *replacement) {
    using namespace contact;
    double lift = std::max(previous, margin - b.z);
    auto ray = cliff::probe(field, surface, a, b + zenith * lift, margin);
    if (ray.end >= 1.) {
        return lift;
    }

    // Raising a boom through the underside can put it inside the same
    // wall. Retract toward the target first. Keep the eye outside the
    // aircraft radius including the offset of the aim point and lens.
    if (replacement) {
        auto place = [&](const cliff::Ray &path) {
            V3 offset = path.d * std::max(0., path.end - cushion);
            if (norm2(offset) < (Hull::radius + 1.) * (Hull::radius + 1.)) {
                return false;
            }
            *replacement = field.origin + a + offset;
            return true;
        };
        if (place(ray)) {
            return 0.;
        }
        // A wall too close for a safe retraction needs a different
        // sight line. Try the tangent first to retain the viewing side.
        auto n = ray.normal, direction = unit(ray.d);
        auto tangent = unit(direction - n * dot(direction, n), zenith);
        auto side = unit(cross(n, zenith), east);
        double radius = std::max(Hull::radius + 1.5, length(b - a));
        for (auto v : {unit(tangent + n * .25), n, zenith, -direction, side, -side}) {
            V3 trial = a + v * radius;
            trial.z = std::max(trial.z, margin);
            if (auto chart = shore::chartFor(surface)) {
                trial.z += shore::camera(*chart, a, trial, margin);
            }
            if (place(cliff::probe(field, surface, a, trial, margin))) {
                return 0.;
            }
        }
    }

    V3 top{a.x, a.y, altitude(UINT16_MAX) + 1.};
    double start = std::max(a.z, cliff::height(field, surface, top) + margin + cushion);
    Skyline skyline{a, b, start, margin, lift};
    auto box = Bounds::sweep(a, b, margin);
    box.high.z = altitude(UINT16_MAX);
    cliff::visit(field, surface, box, skyline);
    return skyline.lift;
}

double correct(const Terrain &field, Point target, Point eye, double margin,
               ContactSurface surface, Point *replacement) {
    V3 a = target - field.origin, b = eye - field.origin;
    auto span = contact::Bounds::sweep(a, b, contact::cushion);
    auto region = contact::relief(field, span);
    auto chart = shore::chartFor(surface);
    double rockLift = chart ? shore::camera(*chart, a, b, margin) : 0.;
    auto cliffs = contact::cliff::enabled(surface);
    if (cliffs && contact::cliff::nearby(field, *cliffs, contact::cliff::expand(span, margin))) {
        auto expanded = contact::cliff::expand(span, contact::cliff::reach(*cliffs) + margin);
        if (std::min(target.z, eye.z) >= contact::relief(field, expanded).high + margin) {
            return rockLift;
        }
        return cliffCamera(field, surface, a, b, margin, rockLift, replacement);
    }
    // Even a pinned patch adjoining an exposed wall can be almost
    // vertical. Its 60 cm vertical margin may leave a corner of the
    // near plane inside the rock. Check the corrected boom only when
    // the survey bound reaches the lens. The 75 mm near plane at the
    // widest exterior setting fits within a 20 cm radius.
    auto finish = [&](double lift) {
        if (cliffs && replacement) {
            double aperture = std::min(.2, margin);
            auto end = b + zenith * lift;
            auto box = contact::Bounds::sweep(a, end, aperture);
            if (box.low.z < contact::relief(field, box).high &&
                contact::cliff::probe(field, surface, a, end, aperture).end < 1.) {
                return cliffCamera(field, surface, a, b, margin, lift, replacement);
            }
        }
        return lift;
    };
    if (std::min(target.z, eye.z) >= region.high + margin) {
        return finish(rockLift);
    }
    if (region.flat) {
        return finish(std::max(rockLift, region.high + margin - eye.z));
    }

    contact::VertexCache vertices(field, surface);
    auto level = [&](V3 p) { return contact::localGround(field, p, vertices) + margin; };
    // If the aircraft is already closer than the requested margin, taper
    // the margin to the available clearance at the target. An underground
    // target has no unobstructed ray and uses the same limiting solution.
    double start = std::max(target.z, level(a) + contact::cushion);
    double lift = std::max(rockLift, level(b) - eye.z);
    V3 d = b - a;
    Edges x(a.x, d.x), y(a.y, d.y), diagonal(a.x - a.y, d.x - d.y);
    // Between adjacent crossings the height and uncorrected ray are
    // affine. The required lift has form c + k/t, monotone for t > 0.
    for (;;) {
        double t = std::min({x.next, y.next, diagonal.next});
        if (t >= 1.) {
            return finish(lift);
        }
        if (t > 0.) {
            double gap = level(a + d * t) - start;
            lift = std::max(lift, gap / t + start - eye.z);
        }
        x.advance(t);
        y.advance(t);
        diagonal.advance(t);
    }
}
} // namespace

double cameraGroundLift(const Terrain &field, Point target, Point eye, double margin,
                        ContactSurface surface) {
    return correct(field, target, eye, margin, surface, nullptr);
}

Point cameraGroundEye(const Terrain &field, Point target, Point eye, double margin,
                      ContactSurface surface) {
    double lift = correct(field, target, eye, margin, surface, &eye);
    eye.z += lift;
    return eye;
}
} // namespace fly
