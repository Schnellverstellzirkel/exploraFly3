// Independent CPU ray traversal and reflection-plane tests. See research/statecheck.
#include "../research/statecheck/bench.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
using namespace fly;

namespace {
bool diagnose = false;

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

struct Source {
    std::mt19937_64 bits{0x5baefde47d};

    double operator()(double lo, double hi) {
        return lo + (hi - lo) * (double(bits() >> 11) * 0x1p-53);
    }
};

struct Atlas {
    Terrain field;
    Lakes lakes;
    std::vector<int> lake, coast;
    double peak{};
    bool holdout{}, extreme{}, narrow{};
    double aspect = 16. / 9.;
    Atlas() = default;

    explicit Atlas(const char *path) {
        field.load({&path, 1}, 1);
        lakes.find(field);
        int maximum = 0;
        for (int i = 0; i < field.width * field.height; ++i) {
            int code = field.values[i];
            maximum = std::max(maximum, code);
            if (code <= 2048 && code > 1280) {
                coast.push_back(i);
            }
            if (lakes.water[i] >= 245 && code > 2048) {
                lake.push_back(i);
            }
        }
        peak = altitude(maximum);
    }

    Point site(int i) const {
        return field.origin + V3{(i % field.width) * gridStep, (i / field.width) * gridStep,
                                 std::max(0., altitude(field.values[i]))};
    }

    void reversed() {
        std::reverse(field.values.begin(), field.values.end());
        Lakes other;
        other.find(field);
        std::reverse(field.values.begin(), field.values.end());
        size_t changed = 0, either = 0;
        auto &m = lakes.water;
        for (size_t i = 0; i < m.size(); ++i) {
            bool a = m[i] > .448 * 255, b = other.water[m.size() - 1 - i] > .448 * 255;
            changed += a != b;
            either += a || b;
        }
        std::printf("  Flood %zu / %zu bodies, reversal changes %zu of %zu lake cells (%.4g%%)\n",
                    lakes.bodies.size(), other.bodies.size(), changed, either,
                    100. * changed / std::max(size_t(1), either));
    }

    // DDA in XY. Solve the independent bilinear height equation directly on
    // every crossed cell. At 20 km, the quadratic approximation to the local
    // tangent drop is within 0.08 mm of the sphere used in shaders/grid.glsl.
    // Return the reached water level, or -1 for no water.
    double waterLevel(Point eye, V3 ray) const {
        constexpr double earth = 6371000., far = 20000.;
        double horizontal = (ray.x * ray.x + ray.y * ray.y) / (2 * earth);
        double sea = std::numeric_limits<double>::infinity();
        if (ray.z < 0.) {
            double det = ray.z * ray.z - 4 * eye.z * horizontal;
            if (det >= 0.) {
                sea = 2 * eye.z / (-ray.z + std::sqrt(det));
            }
        }
        double end = std::min(far, sea);
        int w = field.width;
        double x0 = (eye.x - field.origin.x) / gridStep, y0 = (eye.y - field.origin.y) / gridStep;
        double vx = ray.x / gridStep, vy = ray.y / gridStep;
        int x = int(std::floor(x0)), y = int(std::floor(y0)), sx = vx > 0. ? 1 : -1,
            sy = vy > 0. ? 1 : -1;
        double tx = vx == 0. ? 1e30 : (x + (sx > 0) - x0) / vx,
               ty = vy == 0. ? 1e30 : (y + (sy > 0) - y0) / vy;
        double dx = vx == 0. ? 1e30 : std::abs(1. / vx), dy = vy == 0. ? 1e30 : std::abs(1. / vy);
        double t = 0.;
        while (t < end && x >= 0 && y >= 0 && x < w - 1 && y < field.height - 1) {
            auto next = std::min({tx, ty, end});
            const double z = eye.z + t * (ray.z + horizontal * t);
            if (z > peak && ray.z >= 0.) {
                return -1.;
            }
            int index = y * w + x;
            const auto *p = field.values.data() + index;
            auto top = std::max({p[0], p[1], p[w], p[w + 1]});
            // Drop is nondecreasing. This deliberately underestimates the
            // minimum ray height to avoid skipping a hit at a cell edge.
            if (top > 2048 && z + std::min(0., ray.z) * (next - t) <= altitude(top)) {
                double u = x0 + vx * t - x, v = y0 + vy * t - y;
                double du = (p[1] - p[0]) / 16., dv = (p[w] - p[0]) / 16.;
                double mixed = (p[0] + p[w + 1] - p[1] - p[w]) / 16.;
                double surface = altitude(p[0]) + du * u + (dv + mixed * u) * v;
                double c = z - surface;
                double b =
                    ray.z + 2 * horizontal * t - vx * (du + v * mixed) - vy * (dv + u * mixed);
                double a = horizontal - vx * vy * mixed;
                double dt = next - t;
                double minimum = c + dt * (b + dt * a);
                if (a > 0 && b < 0 && -b < 2 * a * dt) {
                    minimum = c - b * b / (4 * a);
                }
                if (c <= 0 || minimum <= 0) {
                    double s = 0.;
                    if (c > 0) {
                        s = std::min(dt, 2 * c / (-b + std::sqrt(std::max(0., b * b - 4 * a * c))));
                    }
                    u += s * vx;
                    v += s * vy;
                    const auto *m = lakes.water.data() + index;
                    const double mask = (1. - v) * ((1. - u) * m[0] + u * m[1]) +
                                        v * ((1. - u) * m[w] + u * m[w + 1]);
                    return mask > .448 * 255 ? eye.z + (t + s) * (ray.z + horizontal * (t + s))
                                             : -1.;
                }
            }
            t = next;
            if (tx <= next) {
                x += sx;
                tx += dx;
            }
            if (ty <= next) {
                y += sy;
                ty += dy;
            }
        }
        return sea <= far ? 0. : -1.;
    }

    // The chosen input distributions are camera states, independent of both selectors.
    std::vector<Camera> views(int category, int count) const {
        std::vector<Camera> cameras;
        Source random;
        if (holdout) {
            random.bits.seed(extreme ? 0x1568d52 + category * 513 : 0xacd7bbf + category * 487);
        }
        const auto &sites = category == 1 ? coast : lake;
        if (sites.empty()) {
            return cameras;
        }
        for (int i = 0; i < count; ++i) {
            auto p = site(sites[random.bits() % sites.size()]);
            double yaw = random(-pi, pi);
            double bank = random(-pi * .43, pi * .43);
            const double pitchList[]{-72., -45., -18., -6.5};
            double pitch = rad(pitchList[i % 4]);
            double heightList[]{8., 35., 150., 620.};
            auto eye = p + V3{0, 0, heightList[(i / 4) % 4]};
            if (holdout) {
                eye.z = p.z + std::exp(random(std::log(extreme ? 2.5 : 4.),
                                              std::log(extreme ? 4000. : 1800.)));
                bank = extreme ? random(-pi, pi) : random(-pi * .65, pi * .65);
                pitch = rad(extreme ? random(-90., 18.) : random(-89., 6.));
            }
            if (category == 2) {
                double range = extreme ? random(150., 4500.) : random(400., 3100.);
                eye = p - orientation(yaw).forward * range;
                double clearance = random(60., 600.), overTarget = random(150., 1500.);
                eye.z = std::max(field.ground(eye) + clearance, p.z + overTarget);
                pitch = -std::atan2(eye.z - p.z, range);
                yaw += rad(extreme ? random(-44., 44.) : random(-22., 22.));
            }
            const V3 local = eye - field.origin;
            if (local.x >= 0. && local.y >= 0. && local.x < (field.width - 1) * gridStep &&
                local.y < (field.height - 1) * gridStep) {
                double fov = extreme ? random(18, 123) : holdout ? random(30, 104) : random(46, 84);
                if (narrow) {
                    fov = std::exp(random(std::log(.3), std::log(18.)));
                }
                cameras.push_back({eye, orientation(yaw, pitch, bank), rad(fov)});
            }
        }
        return cameras;
    }
};

void synthetic() {
    Atlas flat;
    flat.field.width = flat.field.height = 65;
    flat.peak = 250.;
    flat.field.values.assign(65 * 65, 3648); // 100 m
    flat.lakes.water.assign(65 * 65, 255);
    const Point origin{320., 320., 130.};
    for (V3 ray : {unit({0, 0, -1}), unit({1, 0, -.2}), unit({-1, 1, -.2}), unit({-1, -1, -.2}),
                   unit({1, -1, -.2})}) {
        require(std::abs(flat.waterLevel(origin, ray) - 100.) < 1.e-10, "lake DDA");
    }
    require(flat.waterLevel(origin, zenith) < 0., "zenith DDA");
    for (int i = 0; i < flat.field.height; ++i) {
        flat.field.values[36 + i * 65] = 6048; // 250 m ridge
        flat.lakes.water[36 + i * 65] = 0;
        flat.lakes.water[35 + i * 65] = 0;
    }
    require(flat.waterLevel(origin, unit({1, 0, -.2})) < 0., "ridge DDA occlusion");
    std::fill(flat.field.values.begin(), flat.field.values.end(), 1024);
    require(flat.waterLevel(origin, -zenith) == 0., "sea DDA");

    const Camera c{{0, 0, 350}, orientation(0, rad(-12))};
    const Lake a{{-500, 1200, 100}, {300, 500, 0}, 6000};
    Lake b = a;
    b.centre.x *= -1;
    std::array<Lake, 2> pair{a, b};
    Plane first = statecheck::baselinePlane(pair, c), second = mirrorPlane(pair, c);
    std::printf("Equal-height disconnected lakes, weights %.6g / %.6g\n", first.weight,
                second.weight);
    require(second.level == a.centre.z && second.weight == 1., "self-competing mirror plane");
    // The entire camera footprint lies inside a long rectangular lake even
    // with its centre behind the eye. A centre-only test gives zero support.
    const Camera low{{0., 1400., 110.}, orientation(0., rad(-30)), rad(30)};
    std::array<Lake, 1> basin{Lake{{0., 0., 100.}, {100., 2000., 0.}, 8000}};
    for (double x : {-1., 1.}) {
        for (double y : {-1., 1.}) {
            auto ray = low.lens(16. / 9.).ray(x, y);
            auto hit = low.eye + ray * (-10. / ray.z);
            require(std::abs(hit.x) < 100. && std::abs(hit.y) < 2000., "invalid lake footprint");
        }
    }
    Plane near = mirrorPlane(basin, low);
    require(near.level == 100. && near.weight == 1., "lost visible lake with centre astern");
    // Narrow views preserve sea reflections if an elevated lake lies
    // outside all four image corners, even when its centre is ahead.
    std::array<Lake, 1> side{Lake{{1500., 2000., 240.}, {200., 200., 0.}, 1600}};
    for (double aspect : {9. / 16., 16. / 9., 3.2}) {
        for (double roll : {-2.7, -.5, .2, 1.4}) {
            Camera narrow{{0., 0., 500.}, orientation(0., -.13, roll),
                          2. * std::atan(std::tan(rad(.5)) / aspect)};
            Plane open = mirrorView(side, narrow, aspect);
            require(open.level == 0. && open.weight == 1., "off-axis lake at 1 degree");
            narrow.eye.x = 1500.;
            narrow.eye.z = 1500.;
            narrow.axes = orientation(0., -std::atan2(1260., 2000.), roll);
            Plane centred = mirrorView(side, narrow, aspect);
            require(centred.level == 240. && centred.weight == 1., "centred lake at 1 degree");
        }
    }
    std::array<Lake, 33> many{};
    for (size_t i = 0; i < many.size(); ++i) {
        many[i] = pair[i % 2];
        many[i].centre.z += .0625 * (i % 7);
    }
    auto one = mirrorPlane(many, c);
    std::reverse(many.begin(), many.end());
    auto reverse = mirrorPlane(many, c);
    require(std::abs(reverse.level - one.level) < 1.e-12 && reverse.weight == one.weight &&
                one.level >= 100. && one.level <= 100.375 && one.weight == 1.,
            "dense shortlist");
    pair[1].centre.z += .01;
    require(statecheck::choosePlane(pair, c).weight < 1e-4, "distinct-level transition");
    require(mirrorPlane(pair, c).weight == 1., "supported levels competed");
    // Distant planes still fade to sky through an exact tie. Equalize scores
    // by moving the eye along the line between their projected footprints.
    pair[1].centre.z = 200.;
    double lo = -500., hi = 500.;
    auto midpoint = c;
    for (int i = 0; i < 60; ++i) {
        midpoint.eye.x = (lo + hi) * .5;
        auto choice = mirrorPlane(pair, midpoint);
        if (choice.level == a.centre.z) {
            lo = midpoint.eye.x;
        } else {
            hi = midpoint.eye.x;
        }
    }
    require(mirrorPlane(pair, midpoint).weight < 1.e-10, "distinct lake tie failed to fade");
    pair[1].centre.z = 650.;
    require(mirrorPlane(pair, c).level == a.centre.z, "overhead lake selected");
    require(mirrorPlane({}, c).level == 0. && mirrorPlane({}, c).weight == 1., "ocean fallback");
}

struct Stats {
    int rays{}, water{}, dominant{};
    int sea{}, mixed{}, possible{};
    static constexpr int n = statecheck::countMethods;
    std::array<double, n> weighted{};
    std::array<int, n> misses{};

    void merge(const Stats &other) {
        rays += other.rays;
        water += other.water;
        dominant += other.dominant;
        sea += other.sea;
        mixed += other.mixed;
        possible += other.possible;
        for (int k = 0; k < n; ++k) {
            weighted[k] += other.weighted[k];
            misses[k] += other.misses[k];
        }
    }

    void print(const char *label) const {
        std::printf("  %-9s %d/%d water rays, %d majority views\n", label, water, rays, dominant);
        std::printf("  %d sea rays, %d mixed views, %d at best with one plane (%.2f%%)\n", sea,
                    mixed, possible, possible * 100. / std::max(water, 1));
        for (int k = 0; k < n; ++k) {
            std::printf("  %s %.2f%% missed %d", statecheck::names[k],
                        100 * weighted[k] / std::max(water, 1), misses[k]);
        }
        std::puts("");
    }

    void add(const Atlas &atlas, const Camera &camera) {
        std::array<Plane, n> proposals{};
        std::array<double, n> samples{};
        for (int k = 0; k < n; ++k) {
            Plane p = statecheck::methods[k](atlas.field, atlas.lakes.bodies, camera, atlas.aspect);
            require(p.level >= 0. && p.weight >= 0. && p.weight <= 1.,
                    "invalid reflection candidate");
            proposals[k] = p;
        }
        constexpr int width = 13, height = 9;
        std::array<double, width * height> hits;
        auto lens = camera.lens(atlas.aspect);
        int covered = 0, ocean = 0;
        double levels = 0.;
        for (int j = 0; j < height; ++j) {
            for (int i = 0; i < width; ++i) {
                auto ray = lens.ray((2 * i + 1.) / width - 1., (2 * j + 1.) / height - 1.);
                ++rays;
                double level = atlas.waterLevel(camera.eye, ray);
                if (level < 0) {
                    continue;
                }
                ++water;
                hits[covered++] = level;
                ocean += level == 0.;
                levels += level;
                for (int k = 0; k < n; ++k) {
                    auto p = proposals[k];
                    if (std::abs(p.level - level) <= .75) {
                        samples[k] += p.weight;
                    }
                }
            }
        }
        // A single level can support at most the largest interval of
        // width 1.5 m among these rays, even with perfect visibility.
        std::sort(hits.begin(), hits.begin() + covered);
        int best = 0;
        for (int i = 0, first = 0; i < covered; ++i) {
            while (hits[i] - hits[first] > 1.5) {
                ++first;
            }
            best = std::max(best, i - first + 1);
        }
        possible += best;
        sea += ocean;
        mixed += ocean && ocean < covered;
        for (int k = 0; k < n; ++k) {
            require(samples[k] <= best + 1.e-9, "support exceeds single-plane bound");
            weighted[k] += samples[k];
        }
        if (covered > width * height / 2) {
            ++dominant;
            for (int k = 0; k < n; ++k) {
                misses[k] += samples[k] < covered * .5;
            }
            if (diagnose && samples[0] < covered * .5) {
                auto eye = camera.eye;
                std::printf("  miss at %.1f %.1f %.1f, %d rays mean %.2f", eye.x, eye.y, eye.z,
                            covered, levels / covered);
                for (int k = 0; k < n; ++k) {
                    std::printf(" %s %.2f@%.2f", statecheck::names[k], proposals[k].level,
                                proposals[k].weight);
                }
                std::puts("");
            }
        }
    }
};

void measure(const Atlas &atlas, Stats &total) {
    const char *categories[]{"lake", "coast", "approach"};
    for (int category = 0; category < 3; ++category) {
        Stats stats;
        auto views = atlas.views(category, atlas.extreme ? 224 : atlas.holdout ? 640 : 192);
        for (auto &camera : views) {
            stats.add(atlas, camera);
        }
        stats.print(categories[category]);
        total.merge(stats);
    }
}
} // namespace

int main(int argc, char **argv) try {
    synthetic();
    bool benchmark = false, holdout = false, extreme = false, narrow = false;
    statecheck::SixTiles joined;
    Stats total;
    std::array<Stats, 3> stress;
    constexpr double aspects[]{9. / 16., 16. / 9., 3.2};
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--narrow") == 0) {
            narrow = true;
            continue;
        }
        if (std::strcmp(argv[i], "--holdout") == 0) {
            holdout = true;
            continue;
        }
        if (std::strcmp(argv[i], "--extreme") == 0) {
            holdout = extreme = true;
            continue;
        }
        if (std::strcmp(argv[i], "--bench") == 0) {
            benchmark = true;
            continue;
        }
        if (std::strcmp(argv[i], "--diagnose") == 0) {
            diagnose = true;
            continue;
        }
        std::printf("%s\n", argv[i]);
        Atlas atlas(argv[i]);
        atlas.holdout = holdout;
        atlas.narrow = narrow;
        atlas.extreme = extreme;
        if (benchmark) {
            statecheck::cost(atlas);
            joined.add(atlas);
            continue;
        }
        atlas.reversed();
        if (extreme) {
            for (size_t j = 0; j < stress.size(); ++j) {
                atlas.aspect = aspects[j];
                std::printf("  Aspect %.4f\n", atlas.aspect);
                measure(atlas, stress[j]);
            }
            atlas.aspect = 16. / 9.;
        } else {
            measure(atlas, total);
        }
        statecheck::motion(atlas);
    }
    if (benchmark) {
        joined.measure();
    } else if (extreme) {
        for (size_t i = 0; i < stress.size(); ++i) {
            std::printf("Aspect %.4f\n", aspects[i]);
            stress[i].print("Combined");
        }
    } else if (total.rays) {
        total.print("Combined");
    }
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "Water state check failed: %s\n", e.what());
    return 1;
}
