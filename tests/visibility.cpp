#include "visibility.hpp"
#include <array>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

// Independently clip a box's six faces in homogeneous clip space. An
// infinite frustum cannot be enclosed by the box, so testing faces suffices.
using Clip = std::array<long double, 5>;

Clip corner(const Lens &l, long double x, long double y, long double z) {
    const auto product = [=](F4 a) { return x * a.x + y * a.y + z * a.z; };
    const auto w = product(l.forward);
    const auto u = product(l.right) / l.right.w - l.offset.x * w;
    const auto v = -product(l.up) / l.up.w - l.offset.y * w;
    return {w - l.forward.w, w + u, w - u, w + v, w - v};
}

bool intersects(const Clip (&p)[8]) {
    constexpr int faces[6][4]{{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4},
                              {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    for (const auto &face : faces) {
        Clip work[2][10];
        for (int i = 0; i < 4; ++i) {
            work[0][i] = p[face[i]];
        }
        int count = 4;
        for (int k = 0; k < 5 && count; ++k) {
            const auto *src = work[k & 1];
            auto *dst = work[(k + 1) & 1];
            int n = 0;
            for (int i = 0; i < count; ++i) {
                const auto &a = src[i], &b = src[(i + 1) % count];
                if (a[k] >= 0) {
                    dst[n++] = a;
                }
                if ((a[k] >= 0) != (b[k] >= 0)) {
                    const auto t = a[k] / (a[k] - b[k]);
                    for (int m = 0; m < 5; ++m) {
                        dst[n][m] = a[m] + t * (b[m] - a[m]);
                    }
                    ++n;
                }
            }
            count = n;
        }
        if (count) {
            return true;
        }
    }
    return false;
}

struct Stats {
    int checked{}, kept{}, ambiguous{};
};

void testView(const PageGrid &grid, const Camera &c, double aspect, double range, double pad,
              Stats &stats) {
    const auto l = c.lens(aspect);
    std::vector<bool> emitted(grid.pages.size());
    int last = -1;
    forVisiblePages(grid, c, aspect, range, pad, [&](std::uint32_t i) {
        require(i < grid.pages.size() && int(i) > last, "page order");
        require(grid.pages[i].minZ <= grid.pages[i].maxZ, "empty page");
        last = int(i);
        emitted[i] = true;
        ++stats.kept;
    });
    const auto sq = [](long double t) { return t * t; };
    constexpr long double earth = 6371000.L;
    const long double half = 64.L + pad;
    for (int j = 0; j < grid.rows; ++j) {
        const auto y = (j + .5L) * 128 + grid.origin.y - c.eye.y;
        for (int i = 0; i < grid.columns; ++i) {
            ++stats.checked;
            const auto x = (i + .5L) * 128 + grid.origin.x - c.eye.x;
            const auto h = grid.pages[j * grid.columns + i];
            if (h.minZ > h.maxZ || emitted[j * grid.columns + i] ||
                sq(std::max(0.L, std::abs(x) - half)) + sq(std::max(0.L, std::abs(y) - half)) >
                    sq(range)) {
                continue;
            }
            const auto q = sq(std::abs(x) + half) + sq(std::abs(y) + half);
            const auto drop = q / (earth + std::sqrt(earth * earth - q));
            Clip box[8];
            unsigned mask = 0;
            for (int k = 0; k < 8; ++k) {
                const auto z = k & 4 ? h.maxZ : h.minZ - drop;
                box[k] =
                    corner(l, x + (k & 1 ? half : -half), y + (k & 2 ? half : -half), z - c.eye.z);
                for (int m = 0; m < 5; ++m) {
                    mask |= unsigned(box[k][m] >= 0) << m;
                }
            }
            if (mask == 31) {
                ++stats.ambiguous;
                require(!intersects(box), "visible page rejected");
            }
        }
    }
}

void pagePrecision() {
    // All low codes on both sides of page and world boundaries, including
    // negative and off-atlas eyes. A bin is exactly 1/512 metre.
    double worst = 0, near = 0;
    for (int i = 0; i < 65536; ++i) {
        for (auto origin : {-499999.999812477, 0., 499712.125}) {
            const auto centre = origin + (i + .5) / 512.;
            for (double camera :
                 {-500000., centre, centre + 1e-6, centre - 1e-3, centre - 1023.123, 500000.}) {
                const auto eye = pageEye({origin, origin, 0}, {camera, camera, 0});
                require(eye.x == eye.y && eye.dx == eye.dy, "XY conventions");
                const auto value = float(i - eye.x) / 512.f + eye.dx;
                const auto expected =
                    double((static_cast<long double>(origin) - camera) + (i + .5L) / 512);
                const auto error = std::abs(value - expected);
                require(error < std::abs(expected) * 0x1p-22 + 1.e-12, "page eye error");
                worst = std::max(worst, error);
                if (std::abs(expected) < .002) {
                    near = std::max(near, error);
                }
            }
        }
    }
    std::printf("Page transform max %.5g m over the world, %.5g m within 2 mm\n", worst, near);
}

void boundaries() {
    std::vector<PageBounds> pages(9, PageBounds{-2, 2});
    const PageGrid g{{-192, -192, 0}, 3, 3, pages};
    // The camera is exactly on the west edge of the centre page.
    Camera c{{-64, 0, 0}};
    bool centre = false;
    forVisiblePages(g, c, 1., 0., 0., [&](uint32_t id) { centre |= id == 4; });
    require(centre, "missing page on exact edge");
    for (auto &p : pages) {
        p = {};
    }
    forVisiblePages(g, c, 1., 1000., 0., [](uint32_t) { throw std::runtime_error("empty grid"); });
    forVisiblePages({}, c, 1., 1000., 0., [](uint32_t) { throw std::runtime_error("zero grid"); });
}
} // namespace

int main() {
    pagePrecision();
    boundaries();
    constexpr int columns = 31, rows = 23;
    std::vector<PageBounds> bounds(columns * rows);
    std::mt19937_64 rnd(0x9cb34);
    const auto random = [&]() { return double(rnd() >> 11) * 0x1p-53; };
    Stats stats;
    for (int k = 0; k < 1536; ++k) {
        const double x = k % 3 == 0 ? -499998.987654 : (k % 3 == 1 ? 495870.125 : -2048.);
        const double y = k % 4 == 0 ? 496960.66666 : (k % 4 == 1 ? -500000. : -1536.);
        for (auto &h : bounds) {
            h.minZ = float(random() * 1024. - 10.);
            h.maxZ = float(h.minZ + random() * 175.);
            if (rnd() % 11 == 0) {
                h = {};
            }
        }
        PageGrid g{{x, y, 0}, columns, rows, bounds};
        if (k % 2) {
            g.heights = {-10, 1190};
        }
        Camera c{{x + random() * columns * 128, y + random() * rows * 128, random() * 2000 - 500},
                 orientation(k % 9 ? random() * 2 * pi : (k % 4) * pi / 2,
                             k % 7 ? (random() - .5) * pi : (k % 3 - 1) * pi / 2,
                             k % 5 ? (random() - .5) * 2 * pi : 0.),
                 rad(12 + 134 * random())};
        c.offsetX = (random() - .5) / 1920;
        c.offsetY = (random() - .5) / 1080;
        if (k % 13 == 0) {
            c.eye.z = k % 2 ? 31250. : -31250.;
        }
        if (k % 23 == 0) {
            c.eye.x = k % 2 ? -500000. : 500000.;
        }
        if (k % 37 == 0) {
            c.eye.y = k % 2 ? -500000. : 500000.;
        }
        if (k % 11 == 0) {
            c = reflectionOf(c);
        }
        const double range = k % 23 == 0 || k % 37 == 0 ? 1.42e6 : k % 3 ? 3500 : random() * 1500;
        testView(g, c, .5 + 3 * random(), range, random() * 20, stats);
    }
    std::printf(
        "Page bounds %d checked, %d emitted, %d additional rejections verified by clipping\n",
        stats.checked, stats.kept, stats.ambiguous);
    require(stats.kept > 50000 && stats.ambiguous > 0, "insufficient coverage");
}
