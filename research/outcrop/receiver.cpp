// Replay sun visibility of fixed world positions through pans and passes.
// Reads measured receivers from research/ledge/rays.cpp. Output is N frames
// by M stations by two floats (direct visibility, distance from image centre
// in normalised device coordinates). Positions behind nearer objects may
// still be inside the lens. Visibility here is relative to the sun alone.
#include "buffer_dependency.hpp"
#include "contact.lakes.hpp"
#include "frames.hpp"
#include "relief.hpp"
#include "resident_lakes.hpp"
#include "survey.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
using namespace fly;

namespace {
struct Lighting {
    F4 delta, sun;
    RidgeFrame field;
};
struct Station {
    F4 position, normal;
};

std::vector<Station> read(const char *path, Point origin) {
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    std::vector<Station> data;
    while (std::getline(in, line)) {
        std::replace(line.begin(), line.end(), ',', ' ');
        std::istringstream row(line);
        double x, y, d;
        Point p;
        V3 n;
        if (!(row >> x >> y >> d >> p.x >> p.y >> p.z >> n.x >> n.y >> n.z)) {
            throw std::runtime_error("Expected a ray table");
        }
        data.push_back({pack(p - origin), pack(n)});
    }
    if (data.empty() || data.size() > 250000) {
        throw std::runtime_error("Need 1 to 250000 stations");
    }
    return data;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 11) {
        throw std::runtime_error(
            "ridge-pass rays.csv output.f32 x y z yaw pitch sunYaw sunPitch frames");
    }
    Point origin{std::stod(argv[3]), std::stod(argv[4]), std::stod(argv[5])};
    double yaw = rad(std::stod(argv[6])), pitch = rad(std::stod(argv[7]));
    V3 sun = orientation(rad(std::stod(argv[8])), rad(std::stod(argv[9]))).forward;
    int steps = std::stoi(argv[10]);
    if (steps < 16 || steps > 8192) {
        throw std::runtime_error("Need 16–8192 frames per pass");
    }
    auto points = read(argv[1], origin);
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(argv[2], std::ios::binary);
    Gpu gpu;
    gpu.open();
    const char *path = "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    ContactLakes guard;
    Image mask;
    std::vector<Lake> lakes;
    uploadLakes(gpu, mask, lakes, field, &guard);
    Survey cover;
    cover.read(field);
    cover.observed = readCrowns();
    Relief relief;
    relief.create(gpu, field, &mask, &cover, &guard);
    if (!relief.ridge.depth.view) {
        throw std::runtime_error("Enable EF3_OUTCROP for the measurement");
    }
    Buffer hits, rig, result;
    size_t bytes = points.size() * 2 * sizeof(float);
    hits.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, points.data(),
                points.size() * sizeof(Station));
    static_assert(sizeof(Lighting) <= 256);
    rig.create(gpu, 256 * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    result.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass test;
    test.compute(gpu, "ridge-pass.comp",
                 {uniform(rig, 256), storage(hits), storage(result),
                  slot(38, texture(relief.ridge.depth, gpu.nearest))},
                 48);
    Frame frame;
    frame.create(gpu, 0);
    for (int phase = 0; phase < 9; ++phase) {
        int updates = 0;
        for (int i = -24; i < steps; ++i) {
            double t = 2. * pi * std::max(0, i) / steps;
            Camera c{origin, orientation(yaw, pitch), rad(57)};
            if (phase == 0) {
                c.eye += c.axes.right * (24. * std::sin(t));
            } else if (phase == 1) {
                c.axes =
                    orientation(yaw + rad(30.) * std::sin(t), pitch + rad(16.) * std::sin(2. * t));
            } else if (phase == 2) {
                c.eye += c.axes.right * (52. * std::sin(t));
                c.axes = orientation(yaw - rad(53.) * std::sin(t), pitch);
            } else if (phase == 3) {
                c.axes = orientation(yaw + rad(142.) * std::sin(t), pitch);
            } else if (phase == 4) {
                c.eye += c.axes.right * (.01 * std::sin(t));
                c.axes = orientation(yaw + rad(.04) * std::sin(5. * t), pitch);
            } else if (phase == 5) {
                c.eye += c.axes.forward * -1640.;
                c.verticalFov = rad(4.5);
                c.axes =
                    orientation(yaw + rad(2.9) * std::sin(t), pitch + rad(1.7) * std::sin(2. * t));
            } else if (phase == 6) {
                c.eye += c.axes.forward * -887.;
                c.verticalFov = rad(4. + 21. * (1. - std::cos(t)));
            } else if (phase == 7) {
                c.eye += c.axes.forward * -195.;
                c.axes = orientation(yaw + rad(44.) * std::sin(t), pitch);
                c.verticalFov = rad(20.);
            } else {
                c.eye += c.axes.forward * -(125. * (1. - std::cos(t)));
                c.verticalFov = rad(64.);
            }
            auto cmd = frame.begin();
            auto &state = *static_cast<Lighting *>(rig.ptr);
            state.delta = pack(origin - c.eye);
            state.sun = pack(sun);
            bool updated =
                relief.ridge.update(cmd, 0, field, relief.tiles, c, 1.6, sun, relief.outcrop,
                                    relief.instances, relief.indices, state.field);
            if (i >= 0) {
                updates += updated;
                auto view = c.lens(1.6);
                test.bind(cmd, 0, &view);
                vkCmdDispatch(cmd, (points.size() + 63) / 64, 1, 1);
                bufferDependency(cmd, result, 0, bytes, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                 VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                                 VK_ACCESS_2_HOST_READ_BIT);
            }
            frame.submit();
            frame.wait();
            if (i >= 0) {
                out.write(static_cast<const char *>(result.ptr), bytes);
            }
        }
        std::printf("phase %d %d/%d updates\n", phase, updates, steps);
    }
    out.close();
} catch (const std::exception &e) {
    fprintf(stderr, "%s\n", e.what());
    return 2;
}
