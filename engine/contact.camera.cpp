#include "contact.bounds.hpp"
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
} // namespace

double cameraGroundLift(const Terrain &field, Point target, Point eye, double margin,
                        ContactSurface surface) {
    V3 a = target - field.origin, b = eye - field.origin;
    auto span = contact::Bounds::sweep(a, b, contact::cushion);
    auto region = contact::relief(field, span);
    auto chart = shore::chartFor(surface);
    double rockLift = chart ? shore::camera(*chart, a, b, margin) : 0.;
    if (std::min(target.z, eye.z) >= region.high + margin) {
        return rockLift;
    }
    if (region.flat) {
        return std::max(rockLift, region.high + margin - eye.z);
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
            return lift;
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
} // namespace fly
