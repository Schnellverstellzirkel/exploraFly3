#include "shoreflora_trace.hpp"
#include "survey.hpp"
#include "villages_clearance.hpp"
#include "lanes.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace fly::shore;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// Check the SAT support polyhedron against every rendered vertex.
// The packed vertex has at most half a code of error on each axis.
void hulls(Chart &chart) {
    double worst = 0.;
    for (unsigned i = 0; i < shapes; ++i) {
        Block block{0, 0, 0, 1, 127, 127 << 16, i, 255};
        Solid solid(chart, block);
        contact::BlockHull hull(solid);
        for (int j = 0; j < shapeVertices; ++j) {
            auto v = chart.mesh.vertices[i * shapeVertices + j];
            V3 q = V3{double(int16_t(v.xy)), double(int16_t(v.xy >> 16)), double(int16_t(v.zWidth))} /
                   32767.;
            worst = std::max(worst, length(q - hull.vertices[j]));
        }
    }
    printf("%d support hulls, max deviation %.5g diameters\n", shapes, worst);
    require(worst < .000035, "support tolerance");
}

void cast() {
    Terrain f;
    f.width = f.height = 32;
    f.origin = {287310.01, -34870.091, 0};
    f.values.assign(f.width * f.height, 2048);
    auto chart = std::make_shared<Chart>();
    chart->mesh = fractures();
    hulls(*chart);
    ContactLakes lakes;
    lakes.shoreline = chart;
    ContactSurface surface{&lakes};
    // An isolated projecting ledge tests genuine air below an overhang,
    // free of a second terrain or shoreline hit.
    Block block{155 * 512, 130 * 512, 8, 6, 127, 127 << 16, 192, 255};
    chart->blocks.push_back(block);
    chart->banks.push_back({block.page(), 0, 1, 2, 14});
    chart->row = {0, 0, 1};
    auto p = f.origin + block.root();
    auto high = contactHeight(f, p, surface);
    require(high > p.z && high < p.z + 4., "vertical interval");
    require(contactHeight(f, p, {&lakes, false}) == 0., "detail bypass");
    Airframe a, b;
    a.location = p + V3{0, -30, -5};
    b.location = p + V3{0, 30, -5};
    require(!sweepTerrain(f, a, b, surface), "air below ledge");
    a.location.z = b.location.z = p.z + .3;
    auto hit = sweepTerrain(f, a, b, surface);
    require(hit && hit.fraction > .25 && hit.fraction < .5, "high speed sweep");
    require(!sweepTerrain(f, a, b), "no shore in bare fixture");
    auto at = [&](double t) {
        auto body = a;
        body.location += (b.location - a.location) * t;
        body.pose = interpolate(a.pose, b.pose, t);
        return body;
    };
    double worst = 0.;
    for (int i = 0; i < 8; ++i) {
        chart->blocks[0].seed = 192u + i * 7;
        a.pose = attitude(.03 * i, -.015 * i, -.03 * i);
        b.pose = attitude(-.02 * i, .007 * i, .065 * i);
        auto h = sweepTerrain(f, a, b, surface);
        require(h && std::abs(length(h.normal) - 1.) < 1.e-7, "rotating sweep");
        // Compare the continuous cast against bisection on static overlaps.
        double left = 0, right = .49;
        for (int j = 0; j < 19; ++j) {
            double mid = .5 * (left + right);
            auto probe = at(mid);
            if (sweepTerrain(f, probe, probe, surface)) {
                right = mid;
            } else {
                left = mid;
            }
        }
        worst = std::max(worst, std::abs(h.fraction - right) * 60.);
    }
    printf("8 translating and rotating sweeps, %.5f m worst time difference at 60 m/tick\n", worst);
    require(worst < .002, "missed projected lip");
    auto target = p + V3{-17., 0, 1}, eye = p + V3{17., 0, -.3};
    double margin = .9;
    double lift = cameraGroundLift(f, target, eye, margin, surface);
    double sampled = 0;
    for (int i = 1; i <= 16384; ++i) {
        double t = i / 16384.;
        auto q = target + (eye - target) * t;
        sampled = std::max(sampled, (contactHeight(f, q, surface) + margin - q.z) / t);
    }
    printf("camera lift %.6f m, independently sampled %.6f m\n", lift, sampled);
    require(lift > 0. && lift >= sampled - 1.e-7 && lift < sampled + .01, "camera occlusion");
    auto moved = std::move(lakes);
    require(moved.shoreline == chart && contactHeight(f, p, {&moved}) > p.z,
            "moved lake atlas lost bank geometry");
    lakes = std::move(moved);
    lakes.assign(f, {});
    require(!lakes.shoreline && !sweepTerrain(f, a, b, surface), "stale chart after reassignment");
}

void survey(const char *file) {
    Terrain f;
    f.load({&file, 1}, 1, {185012.137, -4350.251, 0.});
    Survey land;
    land.read(f);
    std::vector<Lake> water;
    resident::Runs runs;
    runs.find(f, water);
    ContactLakes lakes;
    lakes.assign(f, runs.spans);
    auto roads = lanes::read("assets/lanes.efl");
    auto region = int(f.regions.at(0, 0));
    // Reserve a strip across genuine shoreline on each atlas.
    village::Enclosure roof{region ? 4296. : -5413., region ? -411. : 9560., .3, 80., 30., 0, region};
    land.clearance = village::makeClearance({&roof, 1});
    Chart chart;
    auto start = Clock::now();
    chart.build(f, lakes, land, roads);
    double ms = elapsed(start);
    unsigned roots = 0, caps = 0, chips = 0, wet = 0, high = 0, low = 0, maxPage = 0;
    double worst = 0.;
    std::optional<Solid> parent;
    for (const auto &bank : chart.banks) {
        maxPage = std::max(maxPage, bank.count);
        parent.reset();
        for (auto &b : std::span(chart.blocks).subspan(bank.first, bank.count)) {
            auto p = b.root();
            double radius = .76 * b.diameter();
            require(radius + std::hypot(b.offset().x, b.offset().y) < blockRadius,
                    "page overhang");
            require(p.z - radius >= bank.low && p.z + radius <= bank.high, "page bounds");
            require(village::clearance(land.clearance, region, p.x, p.y) >= radius + .22,
                    "house obstruction");
            require(lanes::clearance(roads, region, p.x, p.y) >= radius + .22, "road obstruction");
            if ((b.shore & 255) == 255) {
                if (b.offset().z > 0.) {
                    require(bool(parent), "cap lost its root");
                    Solid cap(chart, b);
                    auto z = parent->ceiling(p);
                    double bottom = p.z - b.width;
                    for (int i = 0; i < shapePlanes; ++i) {
                        auto q = cap.planes[i];
                        auto n = cap.axes.world(q.xyz());
                        if (n.z < 0.) {
                            bottom = std::max(bottom, p.z + q.w * b.width / n.z);
                        }
                    }
                    require(z > bottom, "disconnected cap");
                    ++caps;
                } else {
                    ++roots;
                    auto cell = contact::read(f, int(p.x / gridStep), int(p.y / gridStep), {&lakes});
                    auto h = cell.ground(p.x / gridStep - cell.i, p.y / gridStep - cell.j,
                                         1. / contact::cuts);
                    worst = std::max(worst, std::abs(h.height - p.z));
                }
                parent.emplace(chart, b);
            } else {
                require(bool(parent), "fragment lost mother");
                auto q = parent->local(p);
                for (int i = 0; i < shapePlanes; ++i) {
                    require(parent->side(i, q) < 0., "unbonded fragment");
                }
                ++chips;
            }
            if (std::abs(b.wetHeight() + b.offset().z) < .15 * b.diameter()) {
                ++wet;
            }
            if (b.marine() == 0.) {
                b.bed > 6. ? ++high : ++low;
            }
        }
    }
    printf("%s %.2fms | %zu pages (peak %u) %u roots %u caps %u spalls %u near water "
           "%u inland %u low, %u quota drops, max anchor error %.6g m\n",
           file, ms, chart.banks.size(), maxPage, roots, caps, chips, wet, high, low,
           chart.overflow, worst);
    require(roots > 100 && caps > 100 && wet > 100 && high > 100, "empty shore");
    require(!region || low > 100, "freshwater at sea datum");
    require(worst < .00015, "eroded anchor");
    std::vector<Block> culled(chartLimit);
    unsigned peak = 0;
    start = Clock::now();
    for (auto &bank : chart.banks) {
        auto &b = chart.blocks[bank.first];
        auto q = b.base();
        Camera camera{f.origin + q + zenith * std::min(79., 100. * b.width), orientation(0., rad(-90)), rad(100.)};
        unsigned n = chart.gather(f.origin, camera, 1.78, chartRange, culled.data());
        require(n > 0 && n <= chartLimit, "visible population");
        peak = std::max(peak, n);
    }
    printf("gather peak %u in %zu nadirs averaging %.2f us\n", peak, chart.banks.size(),
           1000. * elapsed(start) / chart.banks.size());
    // Compare real bank approaches at 84 m/s, including treacherous low
    // passes where a sweep can graze both a rock and the parent slope.
    auto plain = lakes;
    lakes.shoreline = std::make_shared<Chart>(std::move(chart));
    std::vector<double> timings;
    unsigned ledges = 0;
    for (auto &bank : lakes.shoreline->banks) {
        auto &b = lakes.shoreline->blocks[bank.first];
        Airframe from, to;
        from.location = f.origin + b.root() + zenith * (2.1 + (bank.key % 7) * .63);
        to.location = from.location + V3{.21, .28, -.006};
        from.pose = attitude(.64, -.01, .012);
        to.pose = attitude(.642, -.011, .015);
        auto bare = sweepTerrain(f, from, to, {&plain});
        start = Clock::now();
        auto hit = sweepTerrain(f, from, to, {&lakes});
        timings.push_back(1000. * elapsed(start));
        require(!bare || (hit && hit.fraction <= bare.fraction + 1.e-10), "lost terrain impact");
        ledges += hit && (!bare || hit.fraction < bare.fraction);
    }
    std::sort(timings.begin(), timings.end());
    printf("%u earlier bank impacts, low sweeps p50/p95/max %.1f/%.1f/%.1f us\n", ledges,
           timings[timings.size() / 2], timings[95 * timings.size() / 100], timings.back());
    require(ledges > 0, "bank clearance never reached");
}
} // namespace

int main() try {
    cast();
    survey("assets/fjord.efh");
    survey("assets/olden.efh");
} catch (const std::exception &e) {
    fprintf(stderr, "%s\n", e.what());
    return 2;
}
