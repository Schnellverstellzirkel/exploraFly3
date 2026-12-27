#include "journey.hpp"
#include "png.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
using namespace fly;

namespace {
struct View {
    const char *name;
    Point target;
    double height, north, east, fov;
};

constexpr View views[]{
    {"oblique", {4660., -2340., 48.}, 90, -330, 125, 29},
    {"vertical", {4710., -2210., 43.}, 450, 0, 0, 58},
    {"court", {4942., -2205., 6.}, 35, 83, -39, 43},
    {"road", {4882., -2206., 6.}, 16, 44, -15, 49},
    {"fields", {4210., 3000., 15.}, 410, -530, 80, 52},
    {"panorama", {4660., -2120., 48.}, 540, -2020, 1400, 35},
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::invalid_argument("habitat DIRECTORY [VIEW]");
    }
    std::filesystem::path folder(argv[1]);
    std::filesystem::create_directories(folder);
    Settings settings;
    settings.size = {1440, 960};
    settings.single = true;
    settings.route = 6;
    Gpu gpu;
    gpu.open();
    Terrain field;
    loadWorld(field, settings);
    Renderer renderer;
    renderer.create(gpu, field, settings.size);
    Point base = field.origin + V3{regionWidth / 2, regionWidth / 2, 0};
    const auto &access = renderer.villages.access;
    std::printf("%u entrances, %u drives, %u footpaths, %u shared, %u bends\n",
                access.entrances, access.drives, access.foot, access.shared, access.bends);
    std::printf("%u fields, %u bytes land use\n", access.parcels, access.bytes);
    std::ofstream out(folder / "roofs.tsv");
    for (auto &b : renderer.villages.roofs) {
        auto p = b.anchor - base;
        out << p.x << '\t' << p.y << '\t' << p.z << '\t' << (b.finish & 15) << '\t'
            << int16_t(b.axis & 65535) / 32767. << '\t' << int16_t(b.axis >> 16) / 32767. << '\t'
            << (b.dimension & 255) * .25 << '\t' << ((b.dimension >> 8) & 255) * .25 << '\n';
    }
    out.close();
    Journey trip(field, settings);
    auto scene = trip.scene;
    scene.sensor.automatic = false;
    scene.light.exposure = 9.;
    scene.time = 5;
    scene.temporal = false;
    Buffer copy;
    copy.create(gpu, 4ull * settings.size.width * settings.size.height,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (auto pose : views) {
        if (argc > 2 && std::string(argv[2]) != pose.name) {
            continue;
        }
        V3 delta{pose.east, pose.north, pose.height};
        Point centre = base + V3{pose.target.x, pose.target.y, pose.target.z};
        double pan = pose.east || pose.north ? std::atan2(-delta.x, -delta.y) : 0.;
        scene.camera = {centre + delta, orientation(pan, -std::asin(delta.z / length(delta))),
                        rad(pose.fov), .1};
        renderer.optics.reset();
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        auto file = folder / (std::string(pose.name) + ".png");
        savePng(file.c_str(), settings.size, copy);
        std::printf("%s  target ground %.1f m, terrain adapted from © Kartverket (CC BY 4.0)\n",
                    file.c_str(), field.ground(centre));
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
