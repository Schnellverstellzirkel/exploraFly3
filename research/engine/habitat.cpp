#include "journey.hpp"
#include "png.hpp"
#include "film.hpp"
#include "villages_clearance.hpp"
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
    {"sheet", {4906., -2212., 9.5}, 11, 24, -23, 29},
    {"facade", {4884., -2209., 7.}, 3.8, 24, 5, 37},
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
    bool fjord = argc > 2 && std::string(argv[2]) == "fjord";
    settings.route = fjord ? 1 : 6;
    if (itinerary::routes.at(settings.route).region != (fjord ? Region::fjord : Region::olden)) {
        throw std::runtime_error("Habitat route moved");
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    loadWorld(field, settings);
    Renderer renderer;
    renderer.create(gpu, field, settings.size);
    Point base = field.origin + V3{regionWidth / 2, regionWidth / 2, 0};
    const auto &access = renderer.villages.access;
    std::printf("%u entrances, %u drives, %u footpaths, %u shared, %u bends\n", access.entrances,
                access.drives, access.foot, access.shared, access.bends);
    std::printf("%u fields, %u plantings, %u bytes land use\n", access.parcels, access.planted,
                access.bytes);
    const auto &land = renderer.forest.woodland->landUse();
    double closest = 8.;
    for (auto &q : land.planted) {
        auto page = q.key % Survey::pages;
        double x = 128 * (page % 320) + (q.tree.x + .5) / 16.;
        double y = 128 * (page / 320) + (q.tree.y + .5) / 16.;
        double free = village::clearance(land.clearance, int(q.key / Survey::pages), x, y);
        closest = std::min(closest, free - q.tree.radius / 32.);
    }
    std::printf("minimum planted crown to built land %.3f m\n", closest);
    if (closest < 0. || !access.planted || land.planted.size() != access.planted) {
        throw std::runtime_error("Missing or obstructed plantings");
    }
    if (fjord) {
        return 0;
    }
    std::ofstream out(folder / "roofs.tsv");
    for (auto &b : renderer.villages.roofs) {
        auto p = b.anchor - base;
        out << p.x << '\t' << p.y << '\t' << p.z << '\t' << (b.finish & 15) << '\t'
            << int16_t(b.axis & 65535) / 32767. << '\t' << int16_t(b.axis >> 16) / 32767. << '\t'
            << (b.dimension & 255) * .25 << '\t' << ((b.dimension >> 8) & 255) * .25 << '\t'
            << ((b.dimension >> 16) & 255) / 16. << '\t' << (b.dimension >> 24) / 16. << '\n';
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
    if (argc > 2 && std::string(argv[2]) == "flyby") {
        constexpr int fps = 60;
        Film film((folder / "flyby.mp4").string(), settings.size.width, settings.size.height, fps);
        // A moving observer and fixed illumination isolate material shimmer.
        scene.aircraft.visible = false;
        scene.temporal = true;
        for (int i = -10; i < fps * 7; ++i) {
            double t = double(std::max(i, 0)) / fps;
            double offset = 32. * (3.5 - t);
            V3 eye{4887. + offset, -2174. + .16 * offset, 25. + .0017 * offset * offset};
            V3 view = unit(V3{4887. + .56 * offset, -2211. + .13 * offset, 8.} - eye);
            scene.camera = {
                base + eye,
                orientation(std::atan2(view.x, view.y), std::asin(view.z), rad(.03 * offset)),
                rad(46.), .1};
            scene.time = 5. + t;
            auto cmd = gpu.begin();
            renderer.record(cmd, 0, field, scene);
            if (i >= 0) {
                renderer.final.readback(cmd, copy);
            }
            gpu.finish(cmd);
            if (i >= 0) {
                auto samples = film.pcm();
                std::fill(samples.begin(), samples.end(), 0.f);
                film.frame(copy.ptr);
            }
        }
        film.finish();
        return 0;
    }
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
