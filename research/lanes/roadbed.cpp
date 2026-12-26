// Fit bounded earthworks on the actual terrain vertex lattice. Authoring only.
#include "heights.hpp"
#include "lanes_profiles.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <zstd.h>

using namespace fly;

namespace {
constexpr int N = gridSide, fine = N * 4, side = 16;

struct Station {
    float x, y, h;
};

struct Segment {
    Station a, b;
    float width, priority, bank;
};

struct Work {
    double sum = 0., total = 0., amount = 0.;

    double bed(double z) const {
        return total == 0. ? z : std::max(.32, z + amount * std::clamp(sum / total - z, -7.8, 7.8));
    }
};

struct Patch {
    Work node[side * side];
};

struct Network {
    Heights terrain = Heights(gridArea);
    std::vector<uint8_t> lake = std::vector<uint8_t>(gridArea);
    std::map<int, Patch> pages;
    size_t count = 0;

    void add(Segment s) {
        double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y, ds = std::hypot(dx, dy);
        if (ds < .01 || s.width < .4 || s.width > 18.) {
            return;
        }
        dx /= ds;
        dy /= ds;
        double radius = s.width * .5;
        int kind = int(s.priority);
        if (kind < 0 || kind > 3) {
            throw std::runtime_error("Road type");
        }
        double shoulder = radius + (kind >= 2 ? 1.95 : 1.55), falloff = kind >= 2 ? 6.5 : 4.5;
        double extent = shoulder + falloff;
        auto at = [](double t) { return int(std::floor(.4 * t)) + fine / 2; };
        int x0 = at(std::min(s.a.x, s.b.x) - extent), x1 = at(std::max(s.a.x, s.b.x) + extent);
        int y0 = at(std::min(s.a.y, s.b.y) - extent), y1 = at(std::max(s.a.y, s.b.y) + extent);
        if (x0 < 8 || y0 < 8 || x1 >= fine - 8 || y1 >= fine - 8) {
            throw std::runtime_error("Out of range");
        }
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                double u = (x - fine / 2) * 2.5 - s.a.x, v = (y - fine / 2) * 2.5 - s.a.y;
                double t = dx * u + dy * v, normal = dx * v - dy * u;
                double overshoot = t - std::clamp(t, 0., ds);
                double distance = std::hypot(normal, overshoot);
                if (distance >= extent) {
                    continue;
                }
                double blend = std::clamp((extent - distance) / falloff, 0., 1.);
                blend = blend * blend * (3. - 2. * blend);
                // Tangent extension avoids scallops between the ends of consecutive
                // segments. Width only affects the shoulder, never the grade.
                double along = std::clamp(t, -1.5, ds + 1.5);
                double slope = std::clamp((s.b.h - s.a.h) / ds, -.32, .32);
                double crown = (kind >= 2 ? .023 : .033) * std::min(shoulder, std::abs(normal));
                double road = s.a.h + along * slope - crown +
                              s.bank * std::clamp(normal, -shoulder, shoulder);
                double w = (kind == 3   ? 8.
                            : kind == 2 ? 4.
                            : kind == 1 ? 1.
                                        : .25) *
                           std::min(ds, 3.) * blend /
                           ((1. + overshoot * overshoot) * (1. + overshoot * overshoot) *
                            (1. + normal * normal));
                int page = (y / side) * (fine / side) + (x / side);
                Work &node = pages[page].node[(y % side) * side + x % side];
                node.total += w;
                node.sum += w * road;
                node.amount = std::max(node.amount, blend);
            }
        }
    }

    bool protectedAnchor(int q, int next) const {
        for (int j : {-N, 0, N}) {
            for (int i : {-1, 0, 1}) {
                if (lake[q + i + j] && next <= terrain[q + i + j] + 7) {
                    return true;
                }
            }
        }
        return false;
    }

    uint16_t fit(const Work &target, int x, int y, bool coarse) {
        if (target.amount < .001) {
            return 0;
        }
        int a = x / 4 + (y / 4) * N;
        if (coarse) {
            if (lake[a] || (terrain[a] <= 2051 && (terrain[a] < 1984 || target.amount < .65 ||
                                                   target.sum < .5 * target.total))) {
                return 0;
            }
            uint16_t next = uint16_t(std::lround((target.bed(altitude(terrain[a])) + 128.) * 16.));
            if (next == terrain[a] || protectedAnchor(a, next)) {
                return 0;
            }
            terrain[a] = next;
            return next;
        }
        int b = a + int(x % 4 != 0), c = a + N * int(y % 4 != 0), d = b + c - a;
        if (lake[a] && lake[b] && lake[c] && lake[d]) {
            return 0;
        }
        auto [lo, hi] = std::minmax({terrain[a], terrain[b], terrain[c], terrain[d]});
        if (hi <= 2051) {
            return 0;
        }
        double u = (x % 4) * .25, v = (y % 4) * .25;
        double z = std::lerp(std::lerp(altitude(terrain[a]), altitude(terrain[b]), u),
                             std::lerp(altitude(terrain[c]), altitude(terrain[d]), u), v);
        if (z < .35 && (z < -4 || target.amount < .65 || target.sum < .5 * target.total)) {
            return 0;
        }
        // Store the unweighted target relative to the bilinear surface.
        // Each endpoint lies in the parent envelope. Bilinear interpolation
        // and the subsequent blend with erosion are both convex.
        double h =
            std::clamp(std::max(.32, z + std::clamp(target.sum / target.total - z, -7.8, 7.8)),
                       altitude(lo), altitude(hi));
        int delta = int(std::round((h - z) * 128.));
        delta = std::clamp(delta, int(std::ceil((altitude(lo) - z) * 128.)),
                           int(std::floor((altitude(hi) - z) * 128.)));
        int weight = std::clamp(int(std::lround(target.amount * 15)), 1, 15);
        return uint16_t((delta * 16) + weight);
    }

    // A separate deck carries traffic over the river. Keep its span clear
    // and hand the road back to the abutment's 20 m approach gradually.
    void crossings() {
        for (auto &span : lanes::profile::spans) {
            for (auto &[key, page] : pages) {
                double left = (key % 1024 - 512) * 40., bottom = (key / 1024 - 512) * 40.;
                if (std::abs(left + 20. - span.centre.x) > 85. ||
                    std::abs(bottom + 20. - span.centre.y) > 85.) {
                    continue;
                }
                for (int k = 0; k < 256; ++k) {
                    V3 p = {left + 2.5 * (k % 16) - span.centre.x,
                            bottom + 2.5 * (k / 16) - span.centre.y, 0.};
                    double s = std::abs(dot(p, span.axis)) - .5 * span.metres;
                    double n = std::abs(dot(p, cross(zenith, span.axis))) - .5 * span.width;
                    double t = std::clamp(std::max((s - 6.) / 12., (n - 8.) / 6.), 0., 1.);
                    page.node[k].amount *= t * t * (3. - 2. * t);
                }
            }
        }
    }

    void pack(std::string id) {
        std::string base = ".cache/lanes/" + id;
        std::ifstream input(base + ".base", std::ios::binary);
        input.read(reinterpret_cast<char *>(terrain.data()), gridArea * 2);
        input.read(reinterpret_cast<char *>(lake.data()), gridArea);
        std::ifstream profiles(base + ".profiles", std::ios::binary);
        Segment s;
        while (profiles.read(reinterpret_cast<char *>(&s), sizeof(s))) {
            add(s);
        }
        if (!input || !profiles.eof() || profiles.gcount() || pages.empty()) {
            throw std::runtime_error("Missing or short data");
        }
        if (id == "olden") {
            crossings();
        }
        // Resolve all coarse anchors before constraining the residuals,
        // including points on a shared edge of two adjacent patches.
        std::vector<uint32_t> data;
        for (bool coarse : {true, false}) {
            size_t baseWord = 0;
            for (auto &[key, page] : pages) {
                if (coarse) {
                    data.resize(baseWord + 129);
                    data[baseWord] = key;
                }
                for (int k = 0; k < 256; k++) {
                    int x = (key % 1024) * 16 + k % 16, y = (key / 1024) * 16 + k / 16;
                    if (coarse != ((x | y) % 4 == 0)) {
                        continue;
                    }
                    uint16_t code = fit(page.node[k], x, y, coarse);
                    data[baseWord + 1 + k / 2] |= uint32_t(code) << (16 * (k % 2));
                    count += code != 0;
                }
                baseWord += 129;
            }
        }
        std::vector<uint32_t> active;
        for (size_t start = 0; start < data.size(); start += 129) {
            auto a = data.begin() + start;
            if (std::any_of(a + 1, a + 129, [](uint32_t i) { return i != 0; })) {
                active.insert(active.end(), a, a + 129);
            }
        }
        size_t bytes = active.size() * 4;
        std::vector<char> packed(ZSTD_compressBound(bytes));
        size_t n = ZSTD_compress(packed.data(), packed.size(), active.data(), bytes, 15);
        if (ZSTD_isError(n)) {
            throw std::runtime_error("Could not encode");
        }
        std::ofstream out("assets/" + id + ".grade.zst", std::ios::binary);
        out.write(packed.data(), n);
        if (!out) {
            throw std::runtime_error("Could not write");
        }
        std::printf("%s  %zu points, %zu active pages, %zu compressed bytes\n", id.c_str(), count,
                    active.size() / 129, n);
    }
};
} // namespace

int main(int argc, char **argv) {
    if (argc == 2) {
        Network{}.pack(argv[1]);
    } else {
        for (auto id : {"olden", "fjord"}) {
            Network{}.pack(id);
        }
    }
}
