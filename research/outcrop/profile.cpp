// Sample terrain by its position on the original survey. Following a point
// through the cut mesh preserves correspondences on overhanging faces.
#include "../ledge/world.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace fly;
using namespace fly::contact;
using cliff::Node;
using cliff::Strip;

Node node(const ledge::World &w, int x, int y) {
    auto cell = contact::read(w.field, x / cuts, y / cuts, {&w.guard});
    double z = cell.sample(double(x % cuts) / cuts, double(y % cuts) / cuts);
    int i = x % patchCells, j = y % patchCells;
    auto window = w.guard.cliffs->at((x - i) / cuts, (y - j) / cuts);
    return {{x * spacing + w.field.origin.x, y * spacing + w.field.origin.y, z},
            window.weight(i, j)};
}

// Locate the CPU contact triangle containing the two barycentric coordinates.
V3 sample(const ledge::World &w, const Strip &s, double u, double v) {
    constexpr int n = Strip::n;
    int i = std::clamp(int(n * u), 0, n - 1);
    int j = std::clamp(int(n * v), 0, n - 1 - i);
    double x = n * u - i, y = n * v - j;
    auto point = [&](int a, int b) {
        auto q = s.at(a, b);
        return q.w == 0. ? q.p : joint::move(w.charts, q.p, w.guard.cliffs->gain * q.w);
    };
    auto b = point(i + 1, j), c = point(i, j + 1);
    if (x + y <= 1. || i + j == n - 1) {
        return point(i, j) * (1. - x - y) + b * x + c * y;
    }
    return point(i + 1, j + 1) * (x + y - 1.) + b * (1. - y) + c * (1. - x);
}

V3 follow(const ledge::World &w, double x, double y) {
    auto p = Point{x, y} - w.field.origin;
    int i = int(p.x / spacing), j = int(p.y / spacing);
    if (i < 0 || j < 0 || i + 1 >= gridSide * cuts || j + 1 >= gridSide * cuts) {
        throw std::out_of_range("Outside survey");
    }
    Node a = node(w, i, j), c = node(w, i + 1, j + 1);
    bool lower = x - a.p.x >= y - a.p.y;
    Node b = lower ? node(w, i + 1, j) : node(w, i, j + 1);
    V3 result;
    bool found = false;
    cliff::split(a, lower ? b : c, lower ? c : b, [&](Strip s) {
        auto u = s.b.p - s.a.p, v = s.c.p - s.a.p, r = V3{x, y} - s.a.p;
        double det = cross(u, v).z;
        if (found || det == 0.) {
            return;
        }
        double t = cross(r, v).z / det, q = cross(u, r).z / det;
        if (std::min({t, q, 1. - t - q}) >= -1.e-9) {
            result = sample(w, s, t, q);
            found = true;
        }
    });
    if (!found) {
        throw std::runtime_error("No strip at survey point");
    }
    return result;
}

void emit(const auto &data) {
    if (std::fwrite(&data, sizeof data, 1, stdout) != 1) {
        throw std::runtime_error("Output failed");
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 4) {
        throw std::invalid_argument("rock-profile asset east north");
    }
    ledge::World w(argv[1]);
    auto centre = Point{std::atof(argv[2]), std::atof(argv[3])} - w.field.origin;
    int x = int(std::round(centre.x / spacing)), y = int(std::round(centre.y / spacing));
    if (x < 200 || y < 200 || std::max(x, y) + 200 >= gridSide * cuts) {
        throw std::out_of_range("Window exceeds survey");
    }
    for (int j = y - 200; j <= y + 200; ++j) {
        for (int i = x - 200; i <= x + 200; ++i) {
            auto a = node(w, i, j);
            emit(std::array{float(a.p.z), float(a.w)});
        }
    }
    // The sampler picks cores on this fixed host, then requests the same
    // positions on every version of the folded mesh.
    std::fflush(stdout);
    std::array<double, 2> xy;
    while (std::fread(xy.data(), sizeof xy, 1, stdin)) {
        auto p = follow(w, xy[0], xy[1]);
        emit(std::array{p.x, p.y, p.z});
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
