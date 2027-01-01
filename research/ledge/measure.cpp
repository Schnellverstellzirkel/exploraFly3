// Match the ten wall stations used in research/outcrop. Keep rendering
// separate from CPU timings and use the exact camera that wrote each ray.
#include "buffer_dependency.hpp"
#include "chase.hpp"
#include "contact.cliff.ray.hpp"
#include "eyewear.hpp"
#include "frames.hpp"
#include "optics.hpp"
#include "relief.hpp"
#include "resident_lakes.hpp"
#include "survey.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace fly;
using namespace fly::contact::cliff;
using Clock = std::chrono::steady_clock;

struct Site {
    const char *map;
    double x, y, azimuth, dip;

    V3 direction() const { return orientation(rad(azimuth), rad(-dip)).forward; }

    Airframe approach(const Terrain &field, double distance, double speed = 125.) const {
        Point face{x, y, field.elevation(x, y)};
        auto p = face - direction() * distance;
        return launch(p, rad(azimuth), rad(-dip), 0., speed);
    }
};

constexpr const char *olden = "assets/olden.efh", *fjord = "assets/fjord.efh";
constexpr Site sites[] = {
    {olden, 3067.5, 3687.5, -16.75, 14.}, {olden, 6155., 392.5, 46.64, 10.},
    {olden, 13420., 2410., 153., 10.},    {olden, 1590., -14540., 118., 11.},
    {olden, -6710., 470., -67., 13.},     {fjord, -3050., 3140., 65., 11.},
    {fjord, -14010., 9600., 80., 12.},    {fjord, 3390., 6250., 165., 13.},
    {fjord, 810., 7750., 26., 14.},       {fjord, -3380., -7520., -13., 15.},
};

constexpr VkExtent2D extent{1920, 1080};
constexpr double aspect = double(extent.width) / extent.height;

Camera observer(const Terrain &field, const Airframe &a, ContactSurface surface, bool exterior) {
    auto axes = a.pose.axes();
    RigStabilizer rig(a.rates);
    if (!exterior) {
        AirView craft{true, true, a.location, axes};
        return eyewear::cockpit(craft, actionFov(aspect, eyewear::wide), HeadMotion(),
                                rig, 2., &a);
    }
    auto roll = chase::initial(axes);
    auto look = chase::look(axes, roll, rig.filteredRates(), 0., 0.);
    auto target = a.location + chase::level(axes, roll).world({0., -.52, .40});
    auto desired = target - chase::distance(17.4, roll) * look.forward;
    auto eye = cameraGroundEye(field, target, desired, .6, surface);
    if (norm2(eye - desired) > 0.) {
        look.forward = unit(target - eye);
        look.right = unit(cross(look.forward, look.up), look.right);
        look.up = cross(look.right, look.forward);
    }
    auto vertical = actionFov(aspect, rad(72));
    return {eye, followFrame(look, vertical, true), vertical, .075};
}

Survey vegetation(const Terrain &field) {
    Survey cover;
    cover.read(field);
    if (!cover.cells[unsigned(Region::olden)].empty()) {
        cover.observed = readCrowns();
    }
    return cover;
}

void capture(const char *file, const char *map) {
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(file);
    out.precision(17);
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.load({&map, 1}, 1);
    auto cover = vegetation(field);
    ContactLakes guard;
    Image mask;
    std::vector<Lake> lakes;
    uploadLakes(gpu, mask, lakes, field, &guard);
    Relief relief;
    relief.create(gpu, field, &mask, &cover, &guard);
    guard.cliffs = relief.outcrop.exposure;
    Image depth;
    depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer copy;
    copy.create(gpu, extent.width * extent.height * sizeof(float), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                true);
    Frame frame;
    frame.create(gpu, 0);
    for (size_t i = 0; i < std::size(sites); ++i) {
        if (std::string_view(sites[i].map) != map) {
            continue;
        }
        auto state = sites[i].approach(field, 12.);
        if (sweepTerrain(field, state, state, {&guard})) {
            throw std::runtime_error("Aircraft inside terrain");
        }
        for (int exterior : {0, 1}) {
            auto camera = observer(field, state, {&guard}, exterior);
            auto packet = frame.begin();
            double density = viewDensity(camera, extent.height, 168.);
            if (guard.cliffs) {
                // A frustum with no eligible patches skips the producer.
                // Keep its diagnostic packet distinct from the last view.
                vkCmdFillBuffer(packet, relief.outcrop.stream.handle, 0, 144, 0);
            }
            relief.draw(packet, 0, field, depth, camera, density);
            depth.readback(packet, copy);
            frame.submit();
            frame.wait();
            auto lens = camera.lens(aspect);
            auto p = camera.eye - field.origin;
            int samples = 0;
            for (int y = -4; y <= 4; ++y) {
                for (int x = -8; x <= 8; ++x) {
                    int u = 971 + 96 * x, v = 545 + 96 * y;
                    float z = static_cast<const float *>(copy.ptr)[u + extent.width * v];
                    V3 d = lens.ray((2 * u + 1.) / extent.width - 1.,
                                    (2 * v + 1.) / extent.height - 1.);
                    double distance = lens.forward.w / (double(z) * dot(d, lens.forward.xyz()));
                    if (distance >= 2. && distance <= 50.) {
                        ++samples;
                        out << i << ' ' << exterior << ' ' << p.x << ' ' << p.y << ' ' << p.z
                            << ' ' << d.x << ' ' << d.y << ' ' << d.z << ' ' << distance << '\n';
                    }
                }
            }
            unsigned strips = 0;
            if (guard.cliffs) {
                const auto &stream = relief.outcrop.stream;
                auto read = gpu.begin();
                bufferDependency(read, stream, 0, 144, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                                 VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                                 VK_ACCESS_2_TRANSFER_READ_BIT);
                VkBufferCopy front{0, 0, 144};
                vkCmdCopyBuffer(read, stream.handle, copy.handle, 1, &front);
                gpu.finish(read);
                auto words = static_cast<const uint32_t *>(copy.ptr);
                strips = words[35];
                if (words[31]) {
                    throw std::runtime_error("Indirect terrain stream over capacity");
                }
            }
            std::printf("%s site %zu %s, %u strips, %d rays\n", map, i,
                        exterior ? "chase" : "F4", strips, samples);
        }
    }
}

struct Sample {
    std::vector<double> data;

    void add(double x) { data.push_back(x); }

    void duration(Clock::time_point t) {
        add(std::chrono::duration<double, std::micro>(Clock::now() - t).count());
    }

    void report(const char *label) {
        if (data.empty()) {
            return;
        }
        std::sort(data.begin(), data.end());
        auto q = [&](double f) { return data[size_t(f * double(data.size() - 1))]; };
        std::printf("%-26s n %5zu p50 %.5g p95 %.5g p99 %.5g max %.5g\n", label, data.size(),
                    q(.5), q(.95), q(.99), data.back());
    }
};

struct World {
    Terrain field;
    ContactLakes guard;
    joint::Charts charts;

    explicit World(const char *map, bool exposed) {
        field.load({&map, 1}, 1);
        std::vector<Lake> lakes;
        resident::Runs runs;
        runs.find(field, lakes);
        guard.assign(field, runs.spans);
        auto p = std::make_shared<joint::Exposure>();
        p->charts = &charts;
        if (exposed) {
            auto cover = vegetation(field);
            if (!p->build(field, &cover, &guard)) {
                throw std::runtime_error("Missing cliff survey");
            }
        } else {
            p->gain = {};
        }
        guard.cliffs = std::move(p);
    }
};

void compare(const char *file, const char *map) {
    for (bool exposed : {false, true}) {
        World w(map, exposed);
        std::ifstream in(file);
        Sample close, glasses, chase;
        int site, exterior;
        int missed = 0;
        V3 p, d;
        double gpu;
        while (in >> site >> exterior >> p.x >> p.y >> p.z >> d.x >> d.y >> d.z >> gpu) {
            if (site < 0 || size_t(site) >= std::size(sites) ||
                std::string_view(sites[site].map) != map) {
                throw std::runtime_error("Wrong map for recorded ray");
            }
            constexpr double far = 60.;
            auto result = probe(w.field, {&w.guard}, p, p + d * far, 0.);
            missed += result.end == 1.;
            double delta = std::abs(far * result.end - gpu);
            (exterior ? chase : glasses).add(delta);
            if (gpu <= 12.) {
                close.add(delta);
            }
        }
        if (!in.eof() || glasses.data.empty() || chase.data.empty()) {
            throw std::runtime_error("Incomplete depth data");
        }
        std::printf("%s · %s CPU · %d misses · absolute ray error in metres\n", map,
                    exposed ? "cliffs" : "heightfield", missed);
        close.report("range <= 12 m");
        glasses.report("F4");
        chase.report("chase");
    }
}

Airframe between(const Airframe &a, const Airframe &b, double t) {
    auto state = a;
    state.location = a.location + (b.location - a.location) * t;
    state.pose = interpolate(a.pose, b.pose, t);
    state.boost = std::lerp(a.boost, b.boost, t);
    auto &x = a.actuators;
    auto &y = b.actuators;
    state.actuators = {std::lerp(x.pitch, y.pitch, t), std::lerp(x.roll, y.roll, t),
                       std::lerp(x.yaw, y.yaw, t), std::lerp(x.boost, y.boost, t),
                       std::lerp(x.brake, y.brake, t)};
    return state;
}

void flight(const char *map, int runs) {
    World w(map, true);
    auto &field = w.field;
    auto plain = w.guard;
    plain.cliffs.reset();
    ContactSurface surface{&w.guard};
    Sample clear, strike, ground, chase, disabled, delay;
    int hits = 0, fails = 0;
    double sum = 0.;
    for (int pass = 0; pass < runs; ++pass) {
        for (auto &site : sites) {
            if (std::string_view(site.map) != map) {
                continue;
            }
            for (double boost : {0., .5, 1.}) {
                auto a = site.approach(field, 39.4 + pass * .109);
                Pilot pilot{.1, -.17, .05};
                if (boost) {
                    pilot.surge = true;
                    a.boost = boost;
                    a.speed = std::lerp(a.speed, 3. * speedOfSound(a.location.z), boost);
                    a.velocity = a.speed * site.direction();
                }
                double path = 0., old = 0., changed = 0.;
                for (int i = 0; i < 144; ++i) {
                    auto b = a;
                    integrate(b, pilot, {}, 1. / 240.);
                    double d = length(b.location - a.location);
                    if (!old) {
                        auto t = Clock::now();
                        auto ref = sweepTerrain(field, a, b, {&plain});
                        if (ref) {
                            old = path + d * ref.fraction;
                        } else {
                            disabled.duration(t);
                        }
                    }
                    if (!changed) {
                        auto t = Clock::now();
                        auto hit = sweepTerrain(field, a, b, surface);
                        if (!hit) {
                            clear.duration(t);
                            t = Clock::now();
                            sum += contactHeight(field, a.location, surface);
                            ground.duration(t);
                            t = Clock::now();
                            sum += observer(field, a, surface, true).eye.z;
                            chase.duration(t);
                        } else {
                            strike.duration(t);
                            ++hits;
                            changed = path + d * hit.fraction;
                            double delta = .001 / d;
                            auto before = between(a, b, hit.fraction - delta);
                            auto after = between(a, b, hit.fraction + delta);
                            if (sweepTerrain(field, before, before, surface) ||
                                !sweepTerrain(field, after, after, surface)) {
                                ++fails;
                            }
                        }
                    }
                    if (old && changed) {
                        delay.add(std::abs(changed - old));
                        break;
                    }
                    a = b;
                    path += d;
                }
                if (!changed || !old) {
                    ++fails;
                }
            }
        }
    }
    std::printf("%s · %d hits, %d failed at ±1 mm, checksum %.4f\n", map, hits, fails, sum);
    clear.report("clear sweep us");
    strike.report("impact sweep us");
    disabled.report("ordinary clear sweep us");
    ground.report("height us");
    chase.report("exterior camera us");
    delay.report("absolute impact shift m");
    if (fails) {
        throw std::runtime_error("Missed contact bracket");
    }
}

// Independent segment/triangle test through a small cube around the
// protected lens. Its corners enclose the 75 mm near plane.
struct Aperture {
    V3 p, d;
    bool blocked{};
    static constexpr double r = .19;

    bool accept(contact::Bounds b) const {
        contact::Interval t;
        return !blocked && t.clip(p.x - b.high.x - r, d.x) && t.clip(b.low.x - p.x - r, -d.x) &&
               t.clip(p.y - b.high.y - r, d.y) && t.clip(b.low.y - p.y - r, -d.y) &&
               t.clip(p.z - b.high.z - r, d.z) && t.clip(b.low.z - p.z - r, -d.z);
    }
    bool begin(contact::Bounds b) const { return accept(b); }

    void face(contact::Triangle f) {
        auto u = f.b - f.a, v = f.c - f.a, a = p - f.a, q = cross(a, u);
        for (int i = 0; i < 9; ++i) {
            V3 path = d;
            if (i < 8) {
                path += V3{i & 1 ? r : -r, i & 2 ? r : -r, i & 4 ? r : -r};
            }
            auto h = cross(path, v);
            double det = dot(u, h);
            if (std::abs(det) < 1.e-14) {
                continue;
            }
            double x = dot(a, h) / det;
            double y = dot(path, q) / det;
            double t = dot(v, q) / det;
            blocked |= x >= 0. && y >= 0. && x + y <= 1. && t >= 0. && t <= 1.;
        }
    }
};

void safety(const char *map) {
    World w(map, true);
    auto &field = w.field;
    ContactSurface surface{&w.guard};
    int sitesTested = 0, count = 0, retracted = 0, turned = 0, failures = 0;
    for (auto &site : sites) {
        if (std::string_view(site.map) != map) {
            continue;
        }
        auto a = site.approach(field, 39.4);
        Impact hit;
        constexpr double step = 1. / 240.;
        for (int i = 0; i < 144; ++i) {
            auto b = a;
            integrate(b, {.1, -.17, .05}, {}, step);
            hit = sweepTerrain(field, a, b, surface);
            if (hit) {
                break;
            }
            a = b;
        }
        if (!hit) {
            throw std::runtime_error("Missed station");
        }
        ++sitesTested;
        auto target = a.location + a.pose * V3{0., -.52, .4};
        for (int j : {-18, 0, 18}) {
            for (int i = 0; i < 360; i += 30) {
                ++count;
                auto direction = orientation(rad(site.azimuth + i), rad(j)).forward;
                auto desired = target + direction * 22.;
                auto eye = cameraGroundEye(field, target, desired, .6, surface);
                if (length(eye - desired) > 1.e-6) {
                    if (dot(unit(eye - target), direction) < 1. - 1.e-8) {
                        ++turned;
                    } else {
                        ++retracted;
                    }
                }
                Aperture probe{target - field.origin, eye - target};
                auto box = contact::Bounds::sweep(probe.p, eye - field.origin, probe.r);
                visit(field, surface, box, probe);
                if (probe.blocked || length(eye - target) < contact::Hull::radius + 1.) {
                    std::printf("Blocked site %.1f %.1f, pan %d tilt %d\n", site.x, site.y, i, j);
                    ++failures;
                }
            }
        }
        auto start = safeRecovery(field, a, hit, surface);
        a = launch(start.point, start.yaw, start.slope);
        for (int i = 0; i < 8 * 240; ++i) {
            auto b = a;
            integrate(b, {}, {}, step);
            if (sweepTerrain(field, a, b, surface)) {
                throw std::runtime_error("Recovery hit a second wall");
            }
            a = b;
        }
    }
    std::printf("%s · %d orbits, %d retracts, %d turns, %d failures, %d recoveries\n", map, count,
                retracted, turned, failures, sitesTested);
    if (failures) {
        throw std::runtime_error("Lens path blocked");
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 4) {
        throw std::invalid_argument("cliff-measure capture|compare|flight|safety olden|fjord "
                                    "[rays.txt|runs]");
    }
    std::string_view name = argv[2], command = argv[1];
    if (name != "olden" && name != "fjord") {
        throw std::invalid_argument("Unknown survey");
    }
    auto map = name == "olden" ? olden : fjord;
    if (command == "safety" && argc == 3) {
        safety(map);
    } else if (command == "capture" && argc == 4) {
        capture(argv[3], map);
    } else if (command == "compare" && argc == 4) {
        compare(argv[3], map);
    } else if (command == "flight" && argc == 4) {
        flight(map, std::max(1, std::atoi(argv[3])));
    } else {
        throw std::invalid_argument("Invalid command or arguments");
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
