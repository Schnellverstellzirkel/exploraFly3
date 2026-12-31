#include "eyewear.hpp"
#include "look_offset.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

void checkArticulation() {
    double stop = 0, delta = 0, yawMax = 0, acc = 0, height = 0, near = 1, dist = 0;
    int count = 0;
    for (double side : {-1., 1.}) {
        for (double slope : {-1., 0., 1.}) {
            for (double load : {-.5, 1., 8.5}) {
                HeadMotion h;
                AirView v;
                v.visible = true;
                v.load = load;
                v.rpm = 1180;
                v.centre = {700001.31, 3819.18, 600.};
                v.axes = orientation(rad(75), rad(29), rad(-62));
                Airframe a, b;
                b.velocity = zenith * ((load - 1) * gravity * Timeline::step);
                for (int j = 0; j < 800; ++j) {
                    double yaw = side * (j < 252 ? 1. : j < 576 ? -1. : 0.) * rad(144);
                    double pitch = rad(81) * slope * (j < 252 ? 1. : -1.);
                    h.advance(a, b, yaw, pitch, true);
                    Camera c = eyewear::cockpit(v, rad(68), h, RigStabilizer{}, j * Timeline::step);
                    const auto &p = v.pilot;
                    V3 f = p.head * north;
                    double pan = std::atan2(f.x, f.y);
                    yawMax = std::max(yawMax, std::abs(pan));
                    stop = std::max(stop, std::abs(pan - h.twist.value));
                    V3 lens = v.axes.local(c.eye - v.centre);
                    delta = std::max(delta, length(lens - p.onHead(wyvern::eye + eyewear::corner)));
                    near = std::min(near, lens.y + .392);
                    V3 l = p.onChest({-.183, -.241, 1.311}), r = p.onChest({.183, -.241, 1.311});
                    dist = std::max(dist, std::abs(l.y - r.y));
                    height = std::max(height, lens.z);
                    acc = std::max(acc, length(lens - wyvern::eye));
                    count++;
                    if (j == 245 && slope == 0. && load == 1.) {
                        printf("limit %.2f eye %.0f %.0f %.0f shoulder tips %.0f mm\n", deg(pan),
                               1000 * lens.x, 1000 * lens.y, 1000 * lens.z, 1000 * (l.y - r.y));
                    }
                }
            }
        }
    }
    if (stop > rad(78.00001) || yawMax > rad(120.) || yawMax < rad(118.) || delta > 2e-10 ||
        near < .04 || dist < .17) {
        throw std::runtime_error("Spectacles, neck or shoulder outside the seated envelope");
    }
    printf("%d: limit %.4f neck %.4f yaw, eye moves %.1fmm, err %.3gmm, max z %.3f, rear clearance "
           "%.3f shoulder excursion %.3f\n",
           count, deg(yawMax), deg(stop), acc * 1000., delta * 1000., height, near, dist);
}

void checkOffset() {
    constexpr auto base = uint32_t(-151);
    auto difference = [](Camera a, Camera b) {
        return std::max({length(a.eye - b.eye), length(a.axes.right - b.axes.right),
                         length(a.axes.forward - b.axes.forward), length(a.axes.up - b.axes.up)});
    };
    double worst = 0., travel = 0.;
    std::array<Camera, 50> reference;
    for (int fps : {1000, 10, 20, 30, 50, 60, 90, 120, 240}) {
        LookOffset look;
        int packet = 114;
        int64_t last = 0;
        for (int frame = 1; frame <= 5 * fps; ++frame) {
            auto ns = 1000000000LL * frame / fps;
            while (packet * 1000000LL <= ns && packet <= 750) {
                look.push(base + packet, packet < 344 ? -2 : 1, packet < 550 ? 0 : 1);
                ++packet;
            }
            double t = ns * 1.e-9;
            Camera c{{5. + 33. * t, 15. + 8. * t, 32. - .6 * t},
                     orientation(.1 * t, .02 * t, .01 * t)};
            auto origin = c;
            look.apply(c, ns - last, base + uint32_t(ns / 1000000), .0022, true);
            if (frame == fps) {
                look.centre();
            }
            if (t < .11 || t >= 4.) {
                if (difference(c, origin) != 0.) {
                    throw std::runtime_error("Carrier still moving at rest");
                }
            }
            travel = std::max(travel, length(c.eye - origin.eye));
            if (frame % (fps / 10) == 0) {
                auto &ref = reference[frame / (fps / 10) - 1];
                if (fps == 1000) {
                    ref = c;
                }
                worst = std::max(worst, difference(c, ref));
            }
            last = ns;
        }
    }
    printf("Carrier · 10–1000 Hz · peak lens travel %.2f mm · cadence error %.3g\n", 1000. * travel,
           worst);
    if (worst > 1e-10 || travel < .05 || travel > .32) {
        throw std::runtime_error("Carrier motion");
    }
}

void checkWearable() {
    // All rapid motion should disappear from the integration state, even
    // when the first tick follows an arbitrary phase on a running engine.
    Airframe a;
    a.load = 1.;
    a.speed = 125.;
    a.power = .75;
    a.rpm = 965.;
    a.rotorPhase = 1.24;
    HeadMotion h;
    for (int j = 0; j < 240; ++j) {
        auto previous = a;
        a.rotorPhase = std::fmod(a.rotorPhase + a.rpm * pi / 30. * Timeline::step, 2. * pi);
        a.separation = j < 120 ? .8 : 0.;
        h.advance(previous, a, 0., 0., true, Timeline::step, true);
        if (norm2(h.turn.value) + norm2(h.turn.rate) + norm2(h.shoulder.value) +
                norm2(h.shoulder.rate) != 0.) {
            throw std::runtime_error("Vibration leaked into replay state");
        }
    }
    V3 periodic = wearable::propeller(a);
    a.rotorPhase += 2. * pi;
    if (length(periodic - wearable::propeller(a)) > 1e-16 || length(periodic) < .00001) {
        throw std::runtime_error("Blade-order phase discontinuity");
    }

    // Second differences isolate the faster motion without requiring
    // ground-truth inputs for a specific gust or a recorded head path.
    auto energy = [&](double tilt, double separation) {
        AirView v;
        v.axes = orientation(.21, -.05, .34);
        v.centre = {24000., -49000., 540.};
        a.separation = separation;
        HeadMotion rider(0., tilt);
        const double vertical = eyewear::field(16. / 9.);
        auto idle = eyewear::view(v, vertical, 0., tilt);
        auto target = idle.eye + idle.axes.forward * .60;
        V3 sum{}, prev{}, older{};
        for (int j = 0; j < 600; ++j) {
            double t = j / 30.;
            a.rotorPhase = std::fmod(t * a.rpm * pi / 30., 2. * pi);
            auto lens = eyewear::cockpit(v, vertical, rider, RigStabilizer{}, t, &a);
            auto physical = eyewear::mounted(v, vertical);
            auto repeated = eyewear::cockpit(v, vertical, rider, RigStabilizer{}, t, &a);
            if (norm2(physical.eye - lens.eye) || norm2(lens.eye - repeated.eye) ||
                norm2(lens.axes.up - repeated.axes.up) || lens.verticalFov != vertical ||
                length(lens.axes.forward - physical.axes.forward) > RigStabilizer::limit) {
                throw std::runtime_error("Optical correction moved the lens or broke repeatability");
            }
            auto point = lens.axes.local(target - lens.eye);
            V3 q{v.axes.local(physical.axes.forward).z, v.axes.local(lens.axes.forward).z,
                 point.z / point.y};
            if (j >= 2) {
                V3 change = q - 2. * prev + older;
                sum += hadamard(change, change);
            }
            older = prev;
            prev = q;
        }
        return sum;
    };
    V3 level = energy(0., 0.), panel = energy(rad(-25.), 0.), buffet = energy(0., .9);
    printf("Glasses · angular RMS after stabilization %.3f · panel / forward %.3f · "
           "separation / attached %.3f\n",
           std::sqrt(level.y / level.x), std::sqrt(panel.z / level.z),
           std::sqrt(buffet.z / level.z));
    if (!(level.x > level.y * 1.4 && level.y > 0. && panel.z < level.z * .16 &&
          buffet.z > level.z * 1.8)) {
        throw std::runtime_error("Head response lost stabilization, near fixation or buffet");
    }

    double half = 0., peak = 0.;
    for (int j = 1; j <= 120; ++j) {
        h.aim(rad(1.), 0., Timeline::step, true, true);
        double heading = deg(wearable::glance(h).pan.value);
        peak = std::max(peak, heading);
        if (!half && heading >= .5) {
            half = j * Timeline::step;
        }
    }
    if (half < .045 || half > .08 || peak > 1.04) {
        throw std::runtime_error("Glasses lost small corrections");
    }
}

int main() {
    checkWearable();
    checkOffset();
    checkArticulation();
    double largest = 0;
    for (double aspect : {.5625, .75, 1., 16. / 9., 2.4}) {
        double v = eyewear::setZoom(1., -999., aspect);
        for (double zoom : {v, eyewear::setZoom(1., 999., aspect)}) {
            Camera c{{}, orientation(.4, .1), zoom};
            AirView plane{};
            plane.visible = true;
            eyewear::motion(c, plane, 2.3, 0);
            if (c.verticalFov != zoom) {
                throw std::runtime_error("Glasses changed pilot zoom");
            }
        }
        auto ratio = [&]() { return eyewear::focalRatio(v, aspect); };
        if (std::abs(2. * std::atan(ratio()) - eyewear::wide) > 1.e-12) {
            throw std::runtime_error("Wrong wide lens stop");
        }
        for (int i = 1; i <= 180; ++i) {
            double old = ratio();
            v = eyewear::setZoom(old, .25, aspect);
            if (ratio() > old + 1.e-12) {
                throw std::runtime_error("Reversed zoom");
            }
            if (ratio() < std::tan(.5 * eyewear::horizontal) &&
                std::abs(eyewear::lookGain(ratio()) / ratio() -
                         1. / std::tan(.5 * eyewear::horizontal)) > 1.e-12) {
                throw std::runtime_error("Telephoto sensitivity changed");
            }
        }
        if (std::abs(2. * std::atan(ratio()) - eyewear::narrow) > 1.e-12) {
            throw std::runtime_error("Wrong long lens stop");
        }
        for (int n = -180; n <= 180; n += 3) {
            AirView plane{};
            plane.centre = {180000.112, -92003.14, 4700.9};
            plane.axes = orientation(rad(n), rad(.16 * n), rad(.68 * n));
            const Camera c =
                eyewear::view(plane, eyewear::field(aspect), rad(.72 * n), rad(.31 * n));
            const auto eye = plane.centre + plane.axes.world(wyvern::eye + eyewear::pivot);
            double diff = std::abs(norm2(c.eye - eye) - norm2(eyewear::corner - eyewear::pivot));
            if (diff > 1e-10) {
                throw std::runtime_error("Spectacle baseline changed");
            }
            if (!n && norm2(c.eye - (plane.centre +
                                     plane.axes.world(wyvern::eye + eyewear::corner))) > 1e-18) {
                throw std::runtime_error("Neutral view misaligned");
            }
            const auto lens = c.lens(aspect);
            for (bool chase : {false, true}) {
                Camera following = c;
                following.axes = followFrame(c.axes, following.verticalFov, chase);
                auto centre = following.lens(aspect).project(c.axes.forward * 17.4);
                const double targetY = chase ? .62 : .565;
                if (std::abs(centre.x) > 1.e-6 || std::abs(.5 + .5 * centre.y - targetY) > 1.e-6) {
                    throw std::runtime_error("Follow camera composition changed");
                }
            }
            double angle = std::acos(dot(lens.ray(-1, 0), lens.ray(1, 0)));
            largest = std::max(largest, std::abs(deg(angle - eyewear::horizontal)));
            for (int y = -2; y <= 2; ++y) {
                for (int x = -2; x <= 2; ++x) {
                    auto p = lens.project(lens.ray(x * .5, y * .5) * 7.);
                    if (std::hypot(p.x - x * .5, p.y - y * .5) > 1.e-6) {
                        throw std::runtime_error("Projection and ray disagree");
                    }
                }
            }
        }
    }
    printf("605 pilot attitudes · maximum angle mismatch %.8f deg\n", largest);
    return largest > 1.e-5;
}
