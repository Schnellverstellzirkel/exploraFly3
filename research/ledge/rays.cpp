// Reference sunlight visibility on the same physical shell as swept contact.
#include "camera.hpp"
#include "view_ray.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
using namespace fly;
using namespace fly::contact;
using namespace fly::contact::cliff;

using ledge::ViewRay;
using ledge::World;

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
             double range, double far, const char *path, ledge::Projected *mesh) {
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
            if (!q.trace(w, near, mesh) || q.end * far < near || q.contact.z <= 0.) {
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
            auto box = Bounds::sweep(r.p, r.p + r.d, cushion);
            if (mesh) {
                mesh->visit(box, r);
            } else {
                visit(w.field, {&w.guard}, box, r, sun);
            }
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
    if (argc < 16 || argc > 20) {
        throw std::invalid_argument("cliff-rays FILE x y z heading pitch roll sunHeading "
                                    "sunPitch fov width density exposure height region "
                                    "[step [sunRange [cameraRange [pixelPitch]]]]");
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
    std::optional<ledge::Projected> mesh;
    if (argc > 19) {
        mesh.emplace(w, camera, width, height, num(12), num(19));
    }
    measure(w, camera, sun, width, height, step, range, far, argv[1], mesh ? &*mesh : nullptr);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
