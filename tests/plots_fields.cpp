#include "plots_farms.hpp"
#include "plots_enclosures.hpp"
#include "erosion.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using plots::Farms;

namespace {
void require(bool ok, const char *text) {
    if (!ok) {
        throw std::runtime_error(text);
    }
}

template <class Call> void timing(const char *title, int n, Call trial) {
    using Clock = std::chrono::steady_clock;
    std::vector<double> elapsed;
    elapsed.reserve(n);
    for (int i = -4; i < n; ++i) {
        auto start = Clock::now();
        trial(i + 4);
        auto ms = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        if (i >= 0) {
            elapsed.push_back(ms);
        }
    }
    std::sort(elapsed.begin(), elapsed.end());
    printf("%s p50/p95/p99 %.3f %.3f %.3f µs, %d trials\n", title, elapsed[n / 2],
           elapsed[n * 95 / 100], elapsed[n * 99 / 100], n);
}

struct Distribution {
    double lo = 1e5, hi = -1e5;

    void add(double v) {
        require(std::isfinite(v), "Invalid measurement");
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
};
} // namespace

int main(int argc, char **argv) try {
    const char *path = argc > 1 ? argv[1] : "assets/olden.farms";
    Terrain terrain;
    const char *asset = "assets/olden.efh";
    terrain.load({&asset, 1}, 1);
    ContactLakes contact;
    resident::Runs runs;
    std::vector<Lake> lakes;
    runs.find(terrain, lakes);
    contact.assign(terrain, runs.spans);
    std::vector<uint8_t> water;
    runs.mask(terrain.width, terrain.height, water);
    auto floor = [&](Point p, double spacing = .25) {
        return erosion::ground(terrain, p.x, p.y, water, spacing).height;
    };
    Farms farms;
    farms.place(terrain, contact, path);
    int posts = 0, bales = 0, gates = 0, links = 0, open = 0, braces = 0;
    Distribution wire[3], gaps, bottom, grade, insulator, support;
    auto attachment = [](auto &o) {
        return o.anchor + V3{-o.axis.y, o.axis.x, 0} * (o.axis.z + .038);
    };
    for (size_t i = 0; i < farms.objects.size(); ++i) {
        const auto &o = farms.objects[i];
        Point p = o.anchor;
        V3 u{o.axis.x, o.axis.y, 0}, v = cross(zenith, u);
        require(std::abs(norm2(u) - 1) < 1.e-6, "Broken object frame");
        require(p.z > 0, "Submerged object");
        if (o.shape() == Farms::post) {
            ++posts;
            require(std::abs(p.z - floor(p)) < 1.e-6, "Fence detached");
            require(o.axis.w > 1 && o.axis.w < 2.1, "Unsupported pole");
            if (o.link.w == 0) {
                continue;
            }
            ++links;
            require(i + 1 < farms.objects.size() && farms.objects[i + 1].shape() == Farms::post,
                    "Invalid span");
            auto &next = farms.objects[i + 1];
            auto start = attachment(o);
            require(length(start + o.link.xyz() - attachment(next)) < 1.e-6,
                    "Insulator separation");
            for (int j = 0; j <= 32; ++j) {
                double t = j / 32.;
                auto q = start + o.link.xyz() * t;
                double z = q.z + .60 - 4. * o.link.w * t * (1. - t);
                for (int level = 0; level < 3; ++level) {
                    double h = level < 2 ? floor(q, .25 * (1 << level)) : terrain.ground(q);
                    wire[level].add(z - h);
                }
            }
        } else if (o.shape() == Farms::gate) {
            ++gates;
            open += bool(o.code & 4);
            require(i >= 1 && (farms.objects[i - 1].code & 8), "Unanchored gate");
            require(length(p - farms.objects[i - 1].anchor) < .8, "Broken hinge");
            for (int j = 0; j <= 32; ++j) {
                auto q = p + u * (o.axis.z * j / 32.);
                gaps.add(p.z - .0215 - floor(q));
            }
        } else if (o.shape() == Farms::brace) {
            ++braces;
            require(std::abs(p.z - floor(p)) < 1.e-6, "Brace detached");
            auto d = o.link.xyz();
            auto top = p + d;
            require(length(u * std::hypot(d.x, d.y) + zenith * o.axis.w - d) < 1.e-6,
                    "Broken brace");
            for (double t : {.25, .5, .75, .99}) {
                auto q = p + d * t;
                support.add(q.z - floor(q) - o.axis.z);
            }
            bool anchored = false;
            for (auto &other : farms.objects) {
                if (other.shape() != Farms::post || norm2(other.anchor - top) > 100.) {
                    continue;
                }
                auto delta = top - other.anchor;
                if (std::hypot(delta.x, delta.y) < 1.e-5 && delta.z < other.axis.w &&
                    delta.z > 1.) {
                    anchored = true;
                }
                if (!other.link.w) {
                    continue;
                }
                for (int j = 0; j <= 256; ++j) {
                    double t = j / 256.;
                    auto q = attachment(other) + other.link.xyz() * t;
                    q.z -= 4. * other.link.w * t * (1. - t);
                    for (double z : {.60, 1.}) {
                        auto e = q + zenith * z - p;
                        double s = std::clamp(dot(e, d) / norm2(d), 0., 1.);
                        insulator.add(length(e - d * s) - o.axis.z - .00125);
                    }
                }
            }
            require(anchored, "Brace ends in air");
        } else {
            ++bales;
            bool reserved = false;
            for (auto &c : plots::enclosures()) {
                V3 d = p - Point{c.x, c.y, 0.};
                if (std::abs(dot(d, u)) + o.axis.z < c.length * .5 &&
                    std::abs(dot(d, v)) + o.axis.z < c.width * .5) {
                    reserved = true;
                }
            }
            require(reserved, "Bale outside clearance");
            grade.add(std::hypot(o.link.x, o.link.y));
            for (int j = 0; j < 48; ++j) {
                double angle = j * (2 * pi / 48.);
                double a = std::cos(angle) * o.axis.z, b = std::sin(angle) * o.axis.z;
                auto q = p + u * a + v * b;
                bottom.add(p.z + a * o.link.x + b * o.link.y - floor(q));
            }
            for (size_t j = 0; j < i; ++j) {
                auto &other = farms.objects[j];
                if (other.shape() != Farms::bale) {
                    continue;
                }
                V3 delta = other.anchor - p;
                delta.z = 0;
                require(length(delta) > o.axis.z + other.axis.z + .015, "Interpenetrating bales");
            }
        }
    }
    printf("%d posts, %d links, %d gates incl %d open, %d wrapped rolls. %zu chunks\n", posts,
           links, gates, open, bales, farms.bounds.size());
    printf("Lower wire clearance %.4f..%.4f / %.4f..%.4f / %.4f..%.4f m, gate %.4f..%.4f m\n",
           wire[0].lo, wire[0].hi, wire[1].lo, wire[1].hi, wire[2].lo, wire[2].hi, gaps.lo,
           gaps.hi);
    printf("Bale rim %.4f..%.4f m, slopes %.4f..%.4f\n", bottom.lo, bottom.hi, grade.lo, grade.hi);
    printf("%d braces, wire separation %.4f m, ground gap beyond first quarter %.4f m\n", braces,
           insulator.lo, support.lo);
    require(braces >= 2 * gates && insulator.lo > .012 && support.lo > .02,
            "Brace contact or clearance failure");
    require(posts > 100 && links + gates == posts && open >= 1 && bales >= 4,
            "Incomplete farm survey");
    require(wire[0].lo > .27 && wire[0].hi < .94, "Excessive span");
    require(gaps.lo > .045 && gaps.hi < .68, "Unusable gate");
    require(bottom.hi < .08 && bottom.lo > -.12 && grade.hi < .16, "Bad bale fit");
    std::vector<Farms::Record> records(farms.objects.size());
    for (double altitude : {10., 52., 240., 1320.}) {
        unsigned peak = 0, minCount = UINT32_MAX;
        auto inspect = [&](int i) {
            double t = double(i) / 1024.;
            Camera camera{{5550. + 140. * t, 3910., 18. + altitude},
                          orientation(rad(360. * t), rad(-18. - 21. * t)),
                          rad(58)};
            auto n = farms.packVisible(camera, {1920, 1080}, records.data());
            if (n > records.size()) {
                throw std::runtime_error("Instance overflow");
            }
            peak = std::max(peak, n);
            minCount = std::min(minCount, n);
        };
        timing("pack visible", 1024, inspect);
        printf("Eye %.0f m relative to staging level, %u..%u visible\n", altitude, minCount, peak);
    }
    if (argc > 2) {
        timing("load, interpolate and place", 100,
               [&](int) { farms.place(terrain, contact, path); });
    }
    Terrain vacant;
    vacant.width = vacant.height = gridSide;
    vacant.regions.set(0, 0, Region::fjord);
    farms.place(vacant, {}, "missing file unused");
    require(farms.objects.empty() && farms.packVisible({}, {1920, 1080}, nullptr) == 0,
            "Fallback active");
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
