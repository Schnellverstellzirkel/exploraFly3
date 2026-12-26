#include "foil.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
using namespace fly;

struct Pt {
    double x, y;
};

struct CameraFit {
    V3 right, down, toward;
    double cx, cy, s, i;

    explicit CameraFit(const std::string &path) {
        std::ifstream in(path);
        int width, height;
        in >> width >> height >> cx >> cy >> s >> i;
        for (auto *v : {&right, &down, &toward}) {
            in >> v->x >> v->y >> v->z;
        }
        if (!in || s <= 0 || norm2(cross(right, down) + toward) > 1e-8) {
            throw std::runtime_error(path);
        }
    }

    Pt project(double y, double z) const {
        V3 p{std::copysign(wyvern::halfHull(y, z), toward.x), y, z};
        double f = s / (1 - dot(toward, p) * i);
        return {cx + f * dot(right, p), cy + f * dot(down, p)};
    }

    Pt unproject(Pt pixel) const {
        double y = 0., z = .7;
        for (int k = 0; k < 8; ++k) {
            const auto o = project(y, z), a = project(y + .0001, z), b = project(y, z + .0001);
            double u = pixel.x - o.x, v = pixel.y - o.y;
            double det = (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
            y += .0001 * ((b.y - o.y) * u - (b.x - o.x) * v) / det;
            z += .0001 * ((a.x - o.x) * v - (a.y - o.y) * u) / det;
        }
        Pt p = project(y, z);
        if (std::hypot(p.x - pixel.x, p.y - pixel.y) > .001) {
            throw std::runtime_error("fit diverged");
        }
        return {y, z};
    }
};

// Read-out coordinates on the original scans. The step points are midway
// up each D-shaped door. The warning point is midway from base to apex.
struct Group {
    const char *name;
    Pt warning;
    Pt high{}, low{};
};

constexpr Group plates[]{{"VZ753", {434, 291}, {387, 303.5}, {412.5, 336}},
                         {"VZ751", {553, 173}, {494, 188}, {524, 230}},
                         {"VZ757", {518, 195}},
                         {"VW870", {469, 254}},
                         {"VZ749", {607, 609.5}}};

struct Anchor {
    const char *name;
    Pt Group::*pixel;
    Pt nominal;
};

constexpr Anchor marks[]{{"upper", &Group::high, {.345, .678}},
                         {"lower", &Group::low, {-.092, .252}},
                         {"seat", &Group::warning, {-.374, .963}}};
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::runtime_error("stencil-register DIRECTORY_OF_FITTED_CAMERAS");
    }
    auto front = [](double x) { return wyvern::wingSection(x).point(x, .5).z; };
    constexpr double lead = 1.40;
    double gradient = (front(lead + .0001) - front(lead - .0001)) / .0002;
    double miss = 0.;
    for (int k = -120; k <= 120; ++k) {
        double shift = k * .001;
        miss = std::max(miss, std::abs(front(lead + shift) - front(lead) - shift * gradient));
    }
    printf("At x %.3f, leading z %.6f and slope %.6f, max departure %.3f mm\n", lead, front(lead),
           gradient, miss * 1000.);
    auto [yc, zc] = marks[2].nominal;
    auto half = wyvern::halfHull;
    V3 h{(half(yc + .0001, zc) - half(yc - .0001, zc)) / .0002, 1., 0.};
    V3 v{(half(yc, zc + .0001) - half(yc, zc - .0001)) / .0002, 0., 1.};
    auto up = unit(v - h * (dot(h, v) / dot(h, h)));
    printf("Seat at x %.5f, tangent %.5f %.5f %.5f\n", half(yc, zc), up.x, up.y, up.z);
    double clearance = 1.;
    for (int k = -114; k <= 114; ++k) {
        auto sill = wyvern::railPoint(yc + .001 * k);
        double height = std::sqrt(3.) * .25 * .0254 * 9. + (std::abs(k) <= 38 ? .0185 : 0.);
        double gap = dot(up, sill - V3{half(yc, zc), yc, zc}) - height;
        clearance = std::min(clearance, gap);
    }
    printf("Minimum tangent clearance to body aperture %.2f mm\n", 1000. * clearance);
    for (auto &a : marks) {
        int n = 0;
        double square = 0, y = 0, z = 0;
        for (auto &photo : plates) {
            Pt pixel = photo.*a.pixel;
            if (pixel.x == 0) {
                continue;
            }
            CameraFit cam(std::string(argv[1]) + "/" + photo.name + ".txt");
            Pt p = cam.unproject(pixel), uv = cam.project(a.nominal.x, a.nominal.y);
            double residual = std::hypot(uv.x - pixel.x, uv.y - pixel.y);
            printf("%s %s  inferred y,z %.4f, %.4f   projected %.2f,%.2f    delta %.2f px\n",
                   a.name, photo.name, p.x, p.y, uv.x, uv.y, residual);
            square += residual * residual;
            y += p.x;
            z += p.y;
            ++n;
        }
        printf("  %s  RMS %.3f px   centre %.4f, %.4f m\n", a.name, std::sqrt(square / n), y / n,
               z / n);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
