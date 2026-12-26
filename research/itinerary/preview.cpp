#include "trial.hpp"
#include "mount.hpp"
#include "renderer.hpp"
#include "rhythm.hpp"
#include "png.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
using namespace fly;
using namespace fly::itinerary;

namespace {
template <class T> T number(std::string_view text, T limit) {
    T v;
    auto end = text.data() + text.size();
    auto [p, ec] = std::from_chars(text.data(), end, v);
    if (ec != std::errc{} || p != end || !(v >= 0 && v <= limit)) {
        throw std::invalid_argument("Out of range");
    }
    return v;
}

constexpr std::array<std::string_view, 4> names{"cockpit", "fin", "port", "starboard"};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 6) {
        for (size_t i = 0; i < routes.size(); ++i) {
            std::printf("%zu %.*s\n", i, int(routes[i].name.size()), routes[i].name.data());
        }
        throw std::invalid_argument("itinerary-preview PREFIX INDEX MOUNT WIDTH SECONDS ...");
    }
    const Route &r = routes[number(argv[2], routes.size() - 1)];
    std::string_view chosen = argv[3];
    if (chosen != "all" && std::find(names.begin(), names.end(), chosen) == names.end()) {
        throw std::invalid_argument("Mounts are cockpit, fin, port, starboard or all");
    }
    unsigned width = number(argv[4], 4096u);
    if (width < 128) {
        throw std::invalid_argument("Minimum width is 128");
    }
    VkExtent2D size{width, width * 9 / 16};
    Terrain field;
    std::string path = "assets/" + std::string(filenames[unsigned(r.region)]);
    const char *map = path.c_str();
    field.load({&map, 1}, 1, atlasCentre(r.region));
    Flight f(field, r);
    RigStabilizer stabilization(f.a.rates);

    Scene scene;
    scene.wind = f.wind.breeze;
    scene.weather.wind = f.wind.aloft();
    scene.weather.base = r.base;
    scene.weather.cover = r.cover;
    scene.light.sun = r.sun();
    scene.sensor.automatic = true;

    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (int i = 5; i < argc; ++i) {
        int wanted = int(std::lround(number(argv[i], 75.) * Timeline::hz));
        if (wanted < f.tick) {
            throw std::invalid_argument("Use ascending times");
        }
        while (f.tick < wanted) {
            f.step();
            stabilization.advance(f.a.rates);
        }
        scene.time = f.tick * Timeline::step;
        for (size_t j = 0; j < names.size(); ++j) {
            if (chosen != "all" && chosen != names[j]) {
                continue;
            }
            auto id = Mount(j);
            scene.aircraft = airView(f.a, id == Mount::cockpit);
            scene.aircraft.clearance = f.a.location.z - field.ground(f.a.location);
            auto local =
                mount(id).camera(scene.aircraft, actionFov(double(size.width) / size.height));
            scene.camera = stabilization.apply(local, scene.aircraft.axes);
            if (chosen == "all") {
                renderer.optics.reset();
            }
            auto cmd = gpu.begin();
            renderer.record(cmd, 0, field, scene);
            renderer.final.readback(cmd, copy);
            gpu.finish(cmd);
            auto file = std::string(argv[1]) + "-" + argv[2] + "-" + std::string(names[j]) + "-" +
                        argv[i] + ".png";
            savePng(file.c_str(), size, copy);
            printf("%s · %.1f m AGL\n", file.c_str(), scene.aircraft.clearance);
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
