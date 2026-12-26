#include "trial.hpp"
#include "rig.hpp"
#include "contact.hpp"
#include "renderer.hpp"
#include "png.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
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

struct Pose {
    Airframe a;
    RigStabilizer stabilization;
};

constexpr int spacing = Timeline::hz / 120;
static_assert(spacing * 120 == Timeline::hz);
} // namespace

int main(int argc, char **argv) try {
    bool history = argc > 5 && std::string_view(argv[5]) == "--history";
    int first = history ? 6 : 5;
    if (argc <= first) {
        for (size_t i = 0; i < routes.size(); ++i) {
            std::printf("%zu %.*s\n", i, int(routes[i].name.size()), routes[i].name.data());
        }
        throw std::invalid_argument(
            "itinerary-preview PREFIX INDEX MOUNT WIDTH [--history] SECONDS ...");
    }
    std::vector<size_t> selection;
    std::string_view indices = argv[2];
    for (;;) {
        size_t delimiter = indices.find(',');
        selection.push_back(number(indices.substr(0, delimiter), routes.size() - 1));
        if (delimiter == indices.npos) {
            break;
        }
        indices.remove_prefix(delimiter + 1);
    }
    Region region = routes[selection.front()].region;
    for (size_t index : selection) {
        if (routes[index].region != region) {
            throw std::invalid_argument("Group routes from the same region");
        }
    }
    std::string_view chosen = argv[3];
    if (chosen != "all" && std::find(names.begin(), names.end(), chosen) == names.end()) {
        throw std::invalid_argument("Mounts are cockpit, fin, port, starboard or all");
    }
    unsigned width = number(argv[4], 4096u);
    if (width < 128) {
        throw std::invalid_argument("Minimum width is 128");
    }
    std::vector<int> times;
    for (int i = first; i < argc; ++i) {
        times.push_back(int(std::lround(number(argv[i], 75.) * Timeline::hz)));
    }
    if (!std::is_sorted(times.begin(), times.end())) {
        throw std::invalid_argument("Use ascending times");
    }
    VkExtent2D size{width, width * 9 / 16};
    Terrain field;
    std::string path = "assets/" + std::string(filenames[unsigned(region)]);
    const char *map = path.c_str();
    field.load({&map, 1}, 1, atlasCentre(region));

    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frames queue;
    queue.create(gpu, false);

    // Keep the resident tile, mesh and pipelines across launches.
    for (size_t index : selection) {
        const Route &r = routes[index];
        Flight f(field, r);
        RigStabilizer stabilization(f.a.rates);
        std::array<Pose, 12 * spacing + 1> poses;
        poses[0] = {f.a, stabilization};

        Scene scene;
        scene.wind = f.wind.breeze;
        scene.weather.wind = f.wind.aloft();
        scene.weather.base = r.base;
        scene.weather.cover = r.cover;
        scene.light.sun = r.sun();
        scene.sensor.automatic = true;

        for (int i = first; i < argc; ++i) {
            int wanted = times[i - first];
            while (f.tick < wanted) {
                f.step();
                stabilization.advance(f.a.rates);
                if (wanted - f.tick < int(poses.size())) {
                    poses[f.tick % poses.size()] = {f.a, stabilization};
                }
            }
            // End each short sequence exactly on the requested physics tick,
            // even for odd ticks or overlapping requested time windows.
            int previous = history ? std::min(12, wanted / spacing) : 0;
            for (size_t j = 0; j < names.size(); ++j) {
                if (chosen != "all" && chosen != names[j]) {
                    continue;
                }
                auto id = Mount(j);
                renderer.optics.reset();
                for (int k = 0; k <= previous; ++k) {
                    int tick = wanted - spacing * (previous - k);
                    auto &[a, rig] = poses[tick % poses.size()];
                    scene.time = tick * Timeline::step;
                    scene.aircraft = airView(a, id == Mount::cockpit);
                    scene.aircraft.clearance =
                        a.location.z - contactHeight(field, a.location, {&renderer.contactLakes});
                    scene.camera =
                        observe(scene.aircraft, id, rig, double(size.width) / size.height);
                    auto &frame = queue.slots[k % framesInFlight];
                    frame.wait();
                    auto cmd = frame.begin();
                    renderer.record(cmd, frame.index, field, scene, &frame);
                    if (k == previous) {
                        renderer.final.readback(cmd, copy);
                    }
                    frame.submit();
                }
                queue.drain();
                auto file = std::string(argv[1]) + "-" + std::to_string(index) + "-" +
                            std::string(names[j]) + "-" + argv[i] + ".png";
                savePng(file.c_str(), size, copy);
                printf("%s · %.1f m AGL\n", file.c_str(), scene.aircraft.clearance);
            }
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
