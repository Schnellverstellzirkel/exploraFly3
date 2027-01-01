// Fixed-gain captures and stage timings from the ordinary renderer.
// No modified shader, capture layer or alternate terrain path.
#include "png.hpp"
#include "renderer.hpp"
#include "shoreflora_mesh.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace fly;

namespace {
void report(std::vector<double> &values, const char *label) {
    if (values.empty()) {
        throw std::runtime_error(std::string("missing stage ") + label);
    }
    std::sort(values.begin(), values.end());
    auto last = values.size() - 1;
    printf(" %s %.2f/%.2f", label, values[last / 2], values[last * 95 / 100]);
}

struct View {
    std::string name;
    double x, y, z, az, el, sunAz, sunEl, fov, speed;
};

std::istream &operator>>(std::istream &s, View &v) {
    return s >> v.name >> v.x >> v.y >> v.z >> v.az >> v.el >> v.sunAz >> v.sunEl >> v.fov >>
           v.speed;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 2 && std::string(argv[1]) == "mesh") {
        auto body = shore::fractures();
        return std::fwrite(&body, sizeof(body), 1, stdout) == 1 ? 0 : 1;
    }
    if (argc != 6 && argc != 7) {
        throw std::runtime_error(
            "blocks mesh | output-folder survey views eye|photo|f4 still|move [scale]");
    }
    std::ifstream input(argv[3]);
    std::string mode(argv[4]), action(argv[5]);
    if (!input || !(mode == "eye" || mode == "photo" || mode == "f4") ||
        !(action == "still" || action == "move")) {
        throw std::runtime_error("invalid views or capture mode");
    }
    const int frames = action == "move" ? 32 : 1;
    const int skip = frames > 1 ? 8 : 0;
    int scale = argc == 7 ? std::stoi(argv[6]) : 1;
    if (scale < 1 || scale > 3) {
        throw std::runtime_error("expected scale between one and three");
    }
    const VkExtent2D size{1120u * unsigned(scale), 700u * unsigned(scale)};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.load({argv + 2, 1}, 1);
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frames queue;
    queue.create(gpu, true);
    for (View v; input >> v;) {
        Scene state;
        auto axes = orientation(rad(v.az), rad(v.el));
        state.camera = {{v.x, v.y, v.z}, axes, rad(v.fov)};
        state.sensor.lockedEye = mode == "eye";
        state.sensor.glasses = mode == "f4";
        state.light.sun = orientation(rad(v.sunAz), rad(v.sunEl)).forward;
        state.light.exposure = 9.35;
        std::vector<double> rocks, scree;
        for (int i = -skip; i < frames; ++i) {
            state.time = double(i) / 120.;
            state.camera.eye = Point{v.x, v.y, v.z} + axes.right * (state.time * v.speed);
            auto &frame = queue.slots[(i + skip) % framesInFlight];
            auto cmd = frame.begin();
            bool save = i >= 0 && i % 8 == 0;
            renderer.record(cmd, frame.index, field, state, &frame);
            if (save) {
                renderer.final.readback(cmd, copy);
            }
            frame.submit();
            frame.wait();
            if (i < 0) {
                continue;
            }
            for (unsigned j = 0; j < frame.report.count; ++j) {
                std::string_view stage = frame.report.names[j];
                if (stage == "rocks") {
                    rocks.push_back(1e3 * frame.report.ms[j]);
                }
                if (stage == "scree") {
                    scree.push_back(1e3 * frame.report.ms[j]);
                }
            }
            if (save) {
                std::string file = std::string(argv[1]) + "/" + v.name;
                if (frames > 1) {
                    file += "-" + std::to_string(i);
                }
                savePng((file + ".png").c_str(), size, copy);
            }
        }
        printf("%s", v.name.c_str());
        report(rocks, "rocks");
        report(scree, "scree");
        puts(" us");
    }
    if (!input.eof()) {
        throw std::runtime_error("bad pose");
    }
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
