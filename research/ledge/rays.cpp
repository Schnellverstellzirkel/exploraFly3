// Reference sunlight visibility on the same physical shell as swept contact.
#include "camera.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
using namespace fly;
using namespace fly::contact;
using namespace fly::contact::cliff;

using ledge::World;

// The depth pass projects each vertex onto the eye's tangent chart. At
// 2 km this displacement is already 31 cm. The occlusion query lives
// in the original metric terrain frame, with the original face normal.
double drop(V3 v) {
    constexpr double radius = 6371000.;
    double q = v.x * v.x + v.y * v.y;
    return q / (radius + std::sqrt(radius * radius - q));
}

struct ViewRay : Ray {
    using Ray::Ray;
    Triangle receiver;
    V3 geometric, contact;
    double low{}, high{};

    bool accept(Bounds b) const {
        b.low.z -= high;
        b.high.z -= low;
        return Ray::accept(b);
    }
    bool begin(Bounds b) const { return accept(b); }

    void face(Triangle t) {
        auto shifted = [&](V3 q) { return q - zenith * drop(q - p); };
        Triangle projected{shifted(t.a), shifted(t.b), shifted(t.c)};
        double before = end;
        Ray::face(projected);
        if (end < before) {
            // Recover the exact point on the original triangle, even
            // when the triangle is vertical or faces downward.
            auto u = projected.b - projected.a, v = projected.c - projected.a;
            auto n = cross(u, v), q = (p - projected.a) + d * end;
            double x = dot(cross(q, v), n) / norm2(n);
            double y = dot(cross(u, q), n) / norm2(n);
            receiver = t;
            contact = t.a + (t.b - t.a) * x + (t.c - t.a) * y;
            geometric = unit(cross(t.b - t.a, t.c - t.a), {});
        }
    }

    bool trace(const World &w, double near) {
        // Skip empty boxes in long views. A segment's projection and
        // heights are only a search bound. Every narrow test uses the
        // original full ray, preserving first contact across boundaries.
        double length = fly::length(d);
        double span = reach(*w.guard.cliffs);
        for (double t = near; t < length; t += 32.) {
            auto a = d * (t / length), b = d * std::min(1., (t + 32.) / length);
            low = drop(a) - .001;
            high = drop(b) + .001;
            auto box = Bounds::sweep(p + a, p + b, .001);
            box.low.z += low;
            box.high.z += high;
            if (box.high.z < 0.) {
                break;
            }
            if (box.low.z > relief(w.field, expand(box, span)).high) {
                continue;
            }
            visit(w.field, {&w.guard}, box, *this, d);
            if (end * length <= t + 32.) {
                return end < 1.;
            }
        }
        return end < 1.;
    }
};

struct SunRay : Ray {
    const Triangle &receiver;
    V3 geometric;
    SunRay(const ViewRay &ray, V3 light)
        : Ray(ray.contact, ray.contact + light, 0.), receiver(ray.receiver) {}

    void face(Triangle t) {
        // Skip exactly the emitting triangle. Neighbours are still
        // tested from distance zero so tiny obstructions can be counted.
        if (norm2(t.a - receiver.a) == 0. && norm2(t.b - receiver.b) == 0. &&
            norm2(t.c - receiver.c) == 0.) {
            return;
        }
        double before = end;
        Ray::face(t);
        if (end < before) {
            geometric = unit(cross(t.b - t.a, t.c - t.a), {});
        }
    }
};

void measure(const World &w, const Camera &camera, V3 sun, int width, int height, int step,
             double range, double far, const char *path) {
    auto lens = camera.lens(double(width) / height);
    auto eye = camera.eye - w.field.origin;
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(path);
    out.precision(13);
    out << "u,v,D,x,y,z,nx,ny,nz,cosine,blocker\n";
    int count = 0, back = 0, away = 0, tiny = 0, exit = 0, clear = 0, blocked = 0;
    for (int v = step / 2; v < height; v += step) {
        for (int u = step / 2; u < width; u += step) {
            ++count;
            auto d = lens.ray((2. * u + 1.) / width - 1., (2. * v + 1.) / height - 1.);
            ViewRay q(eye, eye + far * d, 0.);
            double near = camera.nearPlane / dot(d, camera.axes.forward);
            if (!q.trace(w, near) || q.end * far < near || q.contact.z <= 0.) {
                continue;
            }
            V3 n = q.geometric;
            if (dot(n, d) >= -1.e-7) {
                ++back;
                continue;
            }
            double cosine = dot(n, sun);
            if (cosine <= 1.e-7) {
                ++away;
                continue;
            }
            SunRay r(q, range * sun);
            visit(w.field, {&w.guard}, Bounds::sweep(r.p, r.p + r.d, cushion), r, sun);
            double blocker = -1.;
            if (r.end == 1.) {
                ++clear;
            } else if (r.end * range < .01) {
                ++tiny;
                continue;
            } else if (dot(r.geometric, sun) >= -1.e-7) {
                ++exit;
                continue;
            } else {
                ++blocked;
                blocker = r.end * range;
            }
            Point p = w.field.origin + q.contact;
            out << u << ',' << v << ',' << q.end * far << ',' << p.x << ',' << p.y << ','
                << p.z << ',' << n.x << ',' << n.y << ',' << n.z << ',' << cosine << ','
                << blocker << '\n';
        }
    }
    out.close();
    std::printf("%s · %d rays, pitch %d · %d back, %d away, %d <1 cm, %d exit · %d clear %d blocked\n",
                path, count, step, back, away, tiny, exit, clear, blocked);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 16 || argc > 19) {
        throw std::invalid_argument("cliff-rays FILE x y z heading pitch roll sunHeading "
                                    "sunPitch fov width density exposure height region "
                                    "[step [sunRange [cameraRange]]]");
    }
    auto num = [&](int i) {
        double value = std::stod(argv[i]);
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Non-finite argument");
        }
        return value;
    };
    Camera camera{{num(2), num(3), num(4)}, orientation(rad(num(5)), rad(num(6)), rad(num(7))),
                  rad(num(10))};
    V3 sun = orientation(rad(num(8)), rad(num(9))).forward;
    int width = std::stoi(argv[11]), height = std::stoi(argv[14]);
    if (width < 32 || height < 18 || width > 8192 || height > 8192 ||
        !(camera.verticalFov > 0. && camera.verticalFov < pi)) {
        throw std::invalid_argument("Invalid image extent");
    }
    int step = argc > 16 ? std::stoi(argv[16])
                         : std::max(1, int(.5 + std::sqrt(width * height / 7800.)));
    double range = argc > 17 ? num(17) : 30.;
    double far = argc > 18 ? num(18) : 4096.;
    if (step < 1 || step > std::min(width, height) || !(range > .01 && range <= 512.) ||
        !(far > .1 && far <= regionWidth)) {
        throw std::invalid_argument("Invalid sampling limits");
    }
    World w(argv[15]);
    measure(w, camera, sun, width, height, step, range, far, argv[1]);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
