#include "journey.hpp"
#include "resident_resize.hpp"
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

using Volumes = std::array<vapor::Volume, vapor::Field::capacity>;

void verify() {
    Weather air;
    air.base = 1930.;
    air.cover = .65;
    AirView a;
    a.altitude = 1900.;
    a.centre = {5012., 9318., a.altitude};
    a.speed = 125.;
    a.velocity = north * a.speed;
    a.load = 3.6;
    vapor::Field field;
    Volumes volumes;
    auto sample = [&](double t, Point eye) {
        int n = field.update(a, air, t, eye, volumes.data());
        require(n >= 0 && n <= int(volumes.size()), "Packet count");
        for (int i = 0; i < n; ++i) {
            auto &v = volumes[i];
            require(dot(cross(v.x.xyz(), v.y.xyz()), v.z.xyz()) > 0. && v.centre.w > 0.,
                    "Degenerate packet");
            require(length(v.centre.xyz()) < 150., "Disconnected packet");
        }
        return n;
    };
    air.cover = .05;
    require(!sample(0., a.centre), "Dry hard pull");
    air.cover = .65;
    a.load = 1.;
    require(!sample(.01, a.centre), "Straight flight");
    a.load = 3.6;
    require(sample(.02, a.centre) && !field.wakes[0].count, "Invented history at onset");
    for (int i = 1; i <= 30; ++i) {
        a.centre += a.velocity * .01;
        sample(.02 + i * .01, a.centre);
    }
    int n = sample(.32, a.centre);
    require(field.wakes[0].count == vapor::Wake::limit, "Missing tip history");
    auto first = volumes;
    V3 offset{-13., -8., 4.};
    require(sample(.32, a.centre + offset) == n, "Camera affected pressure");
    for (int i = 0; i < n; ++i) {
        require(length(first[i].centre.xyz() - volumes[i].centre.xyz() - offset) < 1.e-5,
                "Camera dragged the air");
    }
    auto parcel = field.wakes[0].parcels[5];
    a.load = 1.;
    a.boost = 1.;
    a.speed = 955.;
    a.axes = orientation(0., 0., rad(45));
    a.velocity = north * a.speed;
    a.centre += a.velocity * .016;
    require(sample(.336, a.centre), "Boost destroyed a live tip core");
    bool found = false;
    for (auto &p : field.wakes[0].parcels) {
        if (p.birth == parcel.birth) {
            found = length(p.at(.336) - parcel.at(.336)) < 1.e-9;
        }
    }
    require(found, "An old parcel moved with the wing");
    require(!sample(.6, a.centre), "Old core survived expiry");
    a.speed = 125.;
    a.velocity = north * a.speed;
    a.boost = 0.;
    a.load = -3.6;
    a.axes = {};
    a.centre.x += 12000.;
    n = sample(.1, a.centre);
    bool inverted = false;
    for (int i = 0; i < n; ++i) {
        const auto &v = volumes[i];
        if (length(v.z.xyz()) > .2) {
            require(v.centre.z < -.3, "Wrong suction face");
            inverted = true;
        }
    }
    require(inverted, "No negative-g pressure lobe");
    a.speed = 0.;
    a.velocity = {};
    sample(.11, a.centre);
    require(!sample(.31, a.centre), "Parked condensation");
}

void checkResize() {
    Gpu gpu;
    gpu.open();
    Settings settings;
    settings.route = 7;
    settings.single = true;
    settings.mount = 0;
    settings.size = {384, 216};
    Terrain field;
    loadWorld(field, settings);
    Journey trip(field, settings);
    trip.look(rad(-97), rad(-13), 0.);
    trip.scene.weather.base = 1750.;
    trip.scene.weather.cover = .65;
    for (int i = 0; i < 3 * Timeline::hz; ++i) {
        Pilot input;
        input.pitch = i >= 2.4 * Timeline::hz ? .85 : 0.;
        trip.step(input);
    }
    Renderer r;
    r.create(gpu, field, settings.size);
    Frames frames;
    frames.create(gpu);
    constexpr VkExtent2D sizes[] = {{384, 216}, {383, 215}, {227, 383}, {647, 363}, {384, 216}};
    for (auto size : sizes) {
        resizeRenderer(r, gpu, size);
        trip.resize(size);
        for (auto &frame : frames.slots) {
            trip.toggleGlasses();
            trip.sample(0.);
            trip.render(frame, r);
            frame.submit();
            frame.wait();
            const auto &report = frame.report;
            bool drawn = false;
            for (unsigned i = 0; i < report.count; ++i) {
                drawn |= std::string_view(report.names[i]) == "vapor";
            }
            require(drawn && r.wingMist.air.wakes[0].count, "Missing vapor after resize");
        }
        std::printf("Vapor active at %u x %u in both frame slots\n", size.width, size.height);
    }
}

void record(const std::filesystem::path &directory, const char *name, unsigned mount,
            unsigned route, bool glasses = false, bool humid = false) {
    Settings settings;
    settings.route = route - 1;
    settings.size = {1920, 1080};
    settings.single = true;
    settings.mount = mount;
    settings.glasses = glasses;
    Terrain field;
    loadWorld(field, settings);
    Journey trip(field, settings);
    if (!mount) {
        trip.look(rad(-97), rad(-13), 0.);
    }
    if (humid) {
        trip.scene.weather.base = 1750.;
        trip.scene.weather.cover = .65;
    }
    for (int i = 0; i < 2 * Timeline::hz; ++i) {
        trip.step({});
    }
    trip.beginRecording();
    vapor::Field mist;
    Volumes volumes;
    int peak = 0;
    for (int i = 0; i < 8 * Timeline::hz; ++i) {
        double t = i * Timeline::step;
        Pilot input;
        input.pitch = t >= .4 && t < 3.6 ? .85 : 0.;
        input.surge = t > 3.9;
        input.boost = input.surge ? 1. : 0.;
        trip.step(input);
        if (i % (Timeline::hz / 30) == 0) {
            trip.sample(0.);
            const auto &s = trip.scene;
            const auto &a = s.aircraft;
            int n = mist.update(a, s.weather, s.time, s.camera.eye, volumes.data());
            if (t <= 4. || route == 4) {
                peak = std::max(peak, n);
            }
            if (i % (Timeline::hz / 10) == 0) {
                double sigma = 0.;
                for (int j = 0; j < n; ++j) {
                    sigma = std::max(sigma, double(volumes[j].centre.w));
                }
                std::printf("%s %.2f G %.2f alt %.0f v %.0f wet %.0f %.2f n %d trail "
                            "%d s %.2f\n",
                            name, t, a.load, a.altitude, a.speed, s.weather.base, s.weather.cover,
                            n, mist.wakes[0].count + mist.wakes[1].count, sigma);
            }
        }
    }
    require(route == 8 ? peak > 0 : peak == 0, "Unexpected wet or dry flight");
    trip.save((directory / name).c_str());
    trip.log->verify();
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("wingmist-flight OUTPUT_DIRECTORY | --resize");
    }
    verify();
    if (std::string_view(argv[1]) == "--resize") {
        checkResize();
        return 0;
    }
    std::filesystem::create_directories(argv[1]);
    record(argv[1], "chase.eft", 4, 8);
    record(argv[1], "glance.eft", 0, 8);
    record(argv[1], "f4.eft", 0, 8, true);
    record(argv[1], "port.eft", 2, 8);
    record(argv[1], "humid.eft", 4, 8, false, true);
    record(argv[1], "damp.eft", 0, 8, true, true);
    record(argv[1], "orbit.eft", 5, 8);
    record(argv[1], "clear.eft", 1, 4);
    record(argv[1], "low.eft", 1, 1);
    record(argv[1], "pull.eft", 1, 8);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
