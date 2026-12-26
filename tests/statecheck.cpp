// CPU geometry and flight invariants spanning the rendering and game-state boundaries.
// Reproduce with research/statecheck/matrix.sh from the repository root.
#include "flight.hpp"
#include "mount.hpp"
#include "patches.hpp"
#include "timeline.hpp"
#include <array>
#include <cstdio>
#include <random>
#include <stdexcept>

namespace {
using namespace fly;

void check(bool valid, const char *message) {
    if (!valid) {
        throw std::runtime_error(message);
    }
}

struct Peak {
    double value{};

    void add(double error) {
        check(std::isfinite(error), "non-finite sample");
        value = std::max(value, std::abs(error));
    }
};

struct Source {
    std::mt19937_64 bits{0x83a1354f};

    double operator()(double lo, double hi) {
        return lo + (hi - lo) * (double(bits() >> 11) * 0x1p-53);
    }
};

void cameraChecks() {
    // All four physical camera mounts. Exercise pole crossings, roll, temporal jitter
    // and near-clip precision at distant world coordinates, including a tall viewport.
    Source random;
    Peak pixels, depth, parity, direction, mountError, reflectedEye;
    int count = 0;
    for (int i = 0; i < 4096; ++i) {
        double heading = random(-pi, pi);
        double pitch = i % 4 ? random(-pi, pi) : (i % 8 ? pi / 2 : -pi / 2);
        double bank = random(-pi, pi);
        auto pose = attitude(heading, pitch, bank);
        AirView craft{
            true, false, {random(-5e5, 5e5), random(-5e5, 5e5), random(2, 31250)}, pose.axes()};
        double width = i % 2 ? 7680 : 2160;
        double height = i % 3 ? 4320 : 2160;
        double aspect = width / height;
        const double vertical = rad(random(22, 112));
        const auto rig = mount(Mount(i % 4));
        double pan = random(-pi, pi), tilt = random(-pi / 2, pi / 2);
        Camera camera = rig.camera(craft, vertical, pan, tilt);
        mountError.add(length(craft.axes.local(camera.eye - craft.centre) - rig.position));
        const auto expected = (pose * attitude(rig.yaw + pan, rig.pitch + tilt)).axes();
        for (auto v : {east, north, zenith}) {
            direction.add(length(camera.axes.world(v) - expected.world(v)));
        }
        camera.offsetX = random(-1, 1) / width;
        camera.offsetY = random(-1, 1) / height;
        const auto lens = camera.lens(aspect);
        constexpr double overscan = 1.12;
        auto mirror = reflectionOf(camera, overscan);
        const double level = random(0, 2000);
        mirror.eye.z += 2 * level;
        check(mirror.offsetX == 0 && mirror.offsetY == 0, "reflection inherited temporal jitter");
        const auto reflected = mirror.lens(aspect);
        const auto a = mirror.axes;
        parity.add(dot(cross(a.right, a.forward), a.up) - 1);
        reflectedEye.add((mirror.eye.z - level) + (camera.eye.z - level));
        const double tanY = std::tan(vertical / 2);
        for (double u : {-1., random(-1, 1), 1.}) {
            for (double v : {-1., random(-1, 1), 1.}) {
                const double x = u + camera.offsetX, y = v + camera.offsetY;
                const V3 vector = expected.world({x * aspect * tanY, 1., -y * tanY});
                const V3 ray = lens.ray(u, v);
                const V3 bounce = reflected.ray(x / overscan, -y / overscan);
                parity.add(length(bounce - V3{ray.x, ray.y, -ray.z}));
                const auto offset = unit(vector);
                parity.add(length(ray - offset));
                double last = 2.;
                for (double axial : {1.00001 * camera.nearPlane, .27, 20., 3e3, 1e6}) {
                    Point object = camera.eye + vector * axial;
                    V3 p = lens.project(pack(object - camera.eye).xyz());
                    pixels.add(std::hypot((p.x - u) * width * .5, (p.y - v) * height * .5));
                    check(0 < p.z && p.z < last && p.z <= 1., "reversed depth order");
                    depth.add(float(p.z) * axial / camera.nearPlane - 1);
                    last = p.z;
                    ++count;
                }
            }
        }
    }
    std::printf(
        "Camera %d projections, max %.6g px, depth %.6g rel, reflection/ray %.6g, mount %.6g m\n",
        count, pixels.value, depth.value, parity.value, mountError.value);
    check(pixels.value < .05 && depth.value < 1.5e-6 && parity.value < 3e-7 &&
              direction.value < 1e-13 && mountError.value < 1e-10 && reflectedEye.value < 2e-11,
          "camera pose, jitter or reflection");
}

// An inclined axis precesses through a complete cone every second.
// q(t) = Rz(wt) Rx(a) Rz(-wt), so body velocity is w (q^{-1} z - z).
double cone(int hz) {
    constexpr double angle = .12, frequency = 2 * pi;
    auto rates = [](double t) {
        return V3{-std::sin(angle) * std::sin(frequency * t),
                  std::sin(angle) * std::cos(frequency * t), std::cos(angle) - 1} *
               frequency;
    };
    auto initial = spin(east * angle);
    auto pose = initial;
    auto dt = 1. / hz;
    for (int i = 0; i < 4 * hz; ++i) {
        pose = advance(pose, rates(i * dt), rates((i + 1) * dt), dt);
    }
    return length((initial.inverse() * pose).vector());
}

void rotationChecks() {
    Source random;
    Peak roundTrip, interpolation;
    for (int i = 0; i < 4096; i++) {
        V3 axis = unit({random(-1, 1), random(-1, 1), random(-1, 1)});
        // Include both Taylor switch neighbours, tiny rotations and both
        // quaternion signs around a half or a full turn.
        const double values[]{
            1e-20,  std::nextafter(.1, 0.), .1, std::nextafter(.1, 1.), pi - 1e-10, pi, pi + 1e-10,
            2 * pi, random(-7 * pi, 7 * pi)};
        V3 euler{random(-pi, pi), random(-pi, pi), random(-pi, pi)};
        Rotation a = attitude(euler.x, euler.y, euler.z);
        for (double value : values) {
            Rotation q = spin(axis * value);
            V3 principal = q.vector();
            check(length(principal) <= pi + 1e-14, "non-principal angle");
            auto b = (a * q).normalized();
            for (auto v : {east, north, zenith}) {
                roundTrip.add(length(spin(principal) * v - q * v));
            }
            double t = random(0, 1);
            auto first = interpolate(a, b, t);
            auto reverse = interpolate(b, a, 1 - t);
            auto opposite = interpolate(a, {-b.w, -b.v}, t);
            // At exactly 180 degrees either direction is a shortest arc.
            auto distance = length((a.inverse() * b).vector());
            interpolation.add(length((a.inverse() * first).vector()) - t * distance);
            if (distance < pi - 1e-12) {
                interpolation.add(length((first.inverse() * reverse).vector()));
                interpolation.add(length((first.inverse() * opposite).vector()));
            }
        }
    }
    double coning = cone(Timeline::hz), half = cone(2 * Timeline::hz);
    std::printf(
        "Rotation worst %.6g, interpolation %.6g rad, 4s coning %.6g rad at 240 Hz, ratio %.6g\n",
        roundTrip.value, interpolation.value, coning, coning / half);
    check(roundTrip.value < 2e-14 && interpolation.value < 2e-14 && coning < 1e-4 &&
              coning / half > 3.9 && coning / half < 4.1,
          "rotation consistency");
}

void timeChecks() {
    Timeline clock;
    Source random;
    using Speed = Timeline::Speed;
    constexpr Speed speeds[]{Speed::paused, Speed::quarter, Speed::half, Speed::normal,
                             Speed::twice};
    constexpr int64_t edges[]{-1,         0,           1,           4'166'666,     4'166'667,
                              99'999'999, 100'000'000, 100'000'001, 12'345'678'901};
    int64_t quarters = 0, lost = 0, tick = 0;
    Peak clockError;
    for (int frame = 0; frame < 50000; ++frame) {
        auto speed = speeds[random.bits() % std::size(speeds)];
        int64_t wall = frame % 2 ? int64_t(random.bits() % 125'000'000)
                                 : edges[random.bits() % std::size(edges)];
        if (speed != Speed::paused && wall > 0) {
            auto accepted = std::min(wall, Timeline::limit);
            quarters += accepted * int(speed);
            lost += wall - accepted;
        }
        clock.advance(wall, speed, [&](int64_t n) {
            check(tick == n, "tick order");
            ++tick;
        });
        const int64_t scaled = quarters * 240;
        check(tick == clock.tick && clock.tick == scaled / 4'000'000'000 &&
                  clock.remainder == scaled % 4'000'000'000 && clock.lost == lost &&
                  clock.fraction() >= 0 && clock.fraction() < 1,
              "timeline accounting");
        clockError.add(clock.shown() - quarters * 2.5e-10);
    }
    std::printf("Timeline 50000 frames, %lld ticks, %lld ns clipped, max error %.6g s\n",
                (long long)tick, (long long)lost, clockError.value);
    check(clockError.value < 2e-12, "timeline clock drift");
}

// Serialize fields explicitly so the comparison ignores padding and includes
// the controls' stored velocity, even when the visible response rounds to zero.
auto record(const Airframe &a) {
    auto &c = a.controls;
    auto &p = a.actuators;
    return std::array{a.location.x,
                      a.location.y,
                      a.location.z,
                      a.velocity.x,
                      a.velocity.y,
                      a.velocity.z,
                      a.pose.w,
                      a.pose.v.x,
                      a.pose.v.y,
                      a.pose.v.z,
                      a.rates.x,
                      a.rates.y,
                      a.rates.z,
                      a.alpha,
                      a.beta,
                      a.speed,
                      a.load,
                      a.power,
                      a.rotorPhase,
                      a.pathSlope,
                      a.separation,
                      a.thrust,
                      a.rpm,
                      a.lever,
                      a.wind.x,
                      a.wind.y,
                      a.wind.z,
                      c.stick.value.x,
                      c.stick.value.y,
                      c.stick.value.z,
                      c.stick.rate.x,
                      c.stick.rate.y,
                      c.stick.rate.z,
                      c.power.value,
                      c.power.rate,
                      c.flaps.value,
                      c.flaps.rate,
                      p.pitch,
                      p.roll,
                      p.yaw,
                      p.boost,
                      p.brake,
                      double(p.cruise),
                      double(p.level)};
}

void replay(const char *file) {
    using Record = decltype(record(Airframe{}));
    constexpr int duration = 36;
    std::vector<Record> baseline;
    baseline.reserve(duration * Timeline::hz);
    for (int fps : {23, 59, 144, 240, 1001}) {
        Timeline clock;
        Airframe a = launch({490000, -478000, 9000}, rad(178), rad(-3), rad(24));
        auto tick = [&](int64_t n) {
            double t = n * Timeline::step;
            Pilot pilot{.17 * std::sin(t * .72), .36 * std::sin(t * 1.1), .061 * std::cos(t * 3.),
                        (n / 211) % 3 == 0 ? .52 : 0., (n / 139) % 5 == 0 ? .27 : 0.};
            pilot.cruise = (n / 751) % 4 != 2;
            pilot.level = (n / 827) % 5 == 3;
            V3 wind{5 * std::cos(.5 * t), 1.5 * std::sin(t), .4 * std::sin(4 * t)};
            integrate(a, pilot, wind, Timeline::step);
            auto values = record(a);
            if (fps == 23) {
                for (auto v : values) {
                    check(std::isfinite(v), "non-finite flight state");
                }
                baseline.push_back(values);
            } else {
                check(baseline.at(n) == values, "cadence-dependent flight state");
            }
        };
        for (int i = 1; i <= duration * fps; ++i) {
            auto elapsed = (i * 1000000000LL) / fps - ((i - 1) * 1000000000LL) / fps;
            clock.advance(elapsed, Timeline::Speed::normal, tick);
        }
        check(clock.tick == duration * Timeline::hz && clock.remainder == 0,
              "missing replay ticks");
    }
    std::printf("Flight 5 cadences, %zu ticks, %zu finite values per tick identical within build\n",
                baseline.size(), Record{}.size());
    if (file) {
        auto f = std::fopen(file, "wb");
        check(f, "cannot open trace");
        for (const auto &values : baseline) {
            check(std::fwrite(values.data(), sizeof(double), values.size(), f) == values.size(),
                  "trace write");
        }
        check(std::fclose(f) == 0, "trace close");
    }
}

void terrainChecks() {
    Source random;
    Terrain field;
    field.origin = {-123123.125, 132486.625, 0};
    field.width = 3 * gridSide;
    field.height = 2 * gridSide;
    // Synthetic plateau all the way across six tile borders. Tree selection
    // uses only bounds, so avoid allocating 192 MiB of dummy heights.
    constexpr double height = 320.;
    constexpr uint16_t code = uint16_t((128 + height) * 16);
    Tiles tiles;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 3; ++x) {
            auto &tree = tiles.trees.emplace_back();
            tree.x = x * gridSide;
            tree.y = y * gridSide;
            tree.nodes.assign((4 * leaves * leaves - 1) / 3, Range{code, code});
        }
    }
    constexpr long double radius = 6371000.L;
    std::vector<Patch> patches(maxPatches);
    Peak nearOffset, farOffset;
    int seen = 0, worst = 0;
    for (int k = 0; k < 288; ++k) {
        double x = (k % 4) * regionWidth + random(-5, 5);
        double y = ((k / 4) % 3) * regionWidth + random(-5, 5);
        constexpr double heights[]{1., .04, 12., 120., 411., 5100., 30000., -140.};
        double h = heights[(k / 12) % std::size(heights)];
        auto eye = field.origin + V3{x, y, height + h};
        auto grid = relativeGrid(field, eye);
        for (double cell : {0., 4096., 8192., 12288.}) {
            auto checkOffset = [&](float anchor, float residual, double absolute) {
                double offset = (float(cell) - anchor) * grid.eye.w - residual;
                double actual = cell * gridStep - absolute;
                (std::abs(actual) < 40 ? nearOffset : farOffset).add(offset - actual);
            };
            checkOffset(grid.anchor.x, grid.eye.x, x);
            checkOffset(grid.anchor.y, grid.eye.y, y);
        }
        auto pitch = k % 4 == 0 ? -pi * .5 : random(-pi / 2, pi / 2);
        double yaw = random(-pi, pi), roll = random(-pi, pi);
        auto axes = orientation(yaw, h < 0 ? -pitch : pitch, roll);
        auto aspect = random(.5, 3.8);
        Camera camera{
            eye, axes, rad(random(12, 134)), .035, random(-.002, .002), random(-.002, .002)};
        auto clearance = tiles.clearance2(field, eye);
        auto count =
            tiles.select(field, camera, aspect, k % 2 ? minDensity : 320., clearance, patches);
        worst = std::max(worst, count);
        const Lens lens = camera.lens(aspect);
        for (double u : {-1., -.91, 0., .91, 1.}) {
            for (double v : {-1., -.91, 0., .91, 1.}) {
                const auto ray = lens.ray(u, v);
                long double b = (radius + h) * ray.z;
                long double c = h * (2 * radius + h);
                auto discriminant = b * b - c;
                if (discriminant < 0) {
                    continue;
                }
                // Smallest positive distance to the plateau's curved surface.
                auto root = std::sqrt(discriminant);
                double d = double(c / (b > 0 || h < 0 ? -b - root : -b + root));
                if (h < 0 && b < 0) {
                    d = double(-b + root);
                }
                if (!(d * dot(ray, axes.forward) > .035)) {
                    continue;
                }
                double tx = (x + d * ray.x) / gridStep, ty = (y + d * ray.y) / gridStep;
                if (!(tx >= 0 && ty >= 0 && tx < field.width && ty < field.height)) {
                    continue;
                }
                bool found = false;
                for (int i = 0; i < count; ++i) {
                    auto p = patches[i];
                    auto span = p.step * patchCells;
                    if (tx >= p.x && ty >= p.y && tx <= p.x + span && ty <= p.y + span) {
                        found = true;
                        break;
                    }
                }
                check(found, "culled visible plateau");
                ++seen;
            }
        }
    }
    std::printf(
        "Terrain %d visible sample hits, peak %d patches, seam %.6g m near and %.6g m distant\n",
        seen, worst, nearOffset.value, farOffset.value);
    check(seen > 900 && nearOffset.value < 1e-6 && farOffset.value < .01,
          "terrain precision or coverage");
}

// Scalar float replay of the seaHit expression in shaders/grid.glsl.
// The point is to isolate conditioning, independently of shader contraction.
float seaHit(float eye, float z) {
    constexpr float earth = 6371000.f;
    float h = std::max(.01f, eye);
    float g = h * (2.f * earth + h);
    float x = (earth + h) * z;
    float det = x * x - g;
    return x < 0.f && det >= 0.f ? g / (-x + std::sqrt(det)) : 1.e12f;
}

void horizonChecks() {
    Source random;
    constexpr long double earth = 6371000.L;
    Peak angular, ordinary, tangent;
    int total = 0, ambiguous = 0;
    for (int i = 0; i < 4096; ++i) {
        float eye = float(std::exp(random(std::log(.01), std::log(31250.))));
        const long double radius = earth + eye;
        const long double q = eye * (2 * earth + eye);
        const long double boundary = -std::sqrt(q) / radius;
        auto compare = [&](float z, bool grazing) {
            ++total;
            const long double x = radius * z;
            const long double discriminant = x * x - q;
            const bool hit = x < 0 && discriminant >= 0;
            float value = seaHit(eye, z);
            if ((value < 1.e10f) != hit) {
                ++ambiguous;
                angular.add(double(std::asin(boundary) - std::asin((long double)z)));
            } else if (hit) {
                auto reference = q / (-x + std::sqrt(discriminant));
                (grazing ? tangent : ordinary).add(double(value / reference - 1));
            }
        };
        compare(-1.f, false);
        compare(1.f, false);
        compare(float(random(-1., double(boundary) * 1.02)), false);
        float lo = float(boundary), hi = lo;
        compare(lo, true);
        for (int j = 0; j < 8; ++j) {
            lo = std::nextafter(lo, -1.f);
            hi = std::nextafter(hi, 1.f);
            compare(lo, true);
            compare(hi, true);
        }
    }
    std::printf("Sea %d rays, common hits rel %.6g ordinary / %.6g tangent, %d near-limb "
                "classifications differ by <= %.6g rad\n",
                total, ordinary.value, tangent.value, ambiguous, angular.value);
    check(ordinary.value < 5.e-6 && tangent.value < 1.e-3 && angular.value < 3.e-8,
          "sea intersection envelope");
}
} // namespace

int main(int argc, char **argv) try {
    cameraChecks();
    rotationChecks();
    timeChecks();
    replay(argc > 1 ? argv[1] : nullptr);
    terrainChecks();
    horizonChecks();
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "State check failed: %s\n", e.what());
    return 1;
}
