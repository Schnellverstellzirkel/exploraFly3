#include "aircraftlight.hpp"
#include "cockpit.hpp"
#include "frames.hpp"
#include "glass.hpp"
#include "material.hpp"
#include "png.hpp"
#include "scene.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
using namespace fly;
using namespace fly::wyvern;

namespace {
struct State {
    F4 origin, x = pack(east), y = pack(north), z = pack(zenith);
    F4 controls{}, rotors{}, instruments{}, engine{};
};

static_assert(sizeof(State) == 128);

void report(const char *label, std::vector<double> &times) {
    std::sort(times.begin(), times.end());
    printf("%s · %zu samples · p50 %.2f µs · p95 %.2f µs · p99 %.2f µs\n", label, times.size(),
           times[times.size() / 2], times[times.size() * 95 / 100], times[times.size() * 99 / 100]);
}
} // namespace

// Model inspection with the production glass, cockpit, lettering, sky,
// camera projection, depth and display passes. No artwork as an input.
int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error(
            "sightsview PATH [yaw pitch fov frames sunYaw sunPitch repeats compare]");
    }
    auto number = [&](int i, double v) { return argc > i ? std::atof(argv[i]) : v; };
    int frames = std::clamp(int(number(5, 0)), 0, 2048);
    uint32_t repeats = std::clamp(int(number(8, 1)), 1, 128);
    // Paired trials expose any side effects on the rest of the glass
    // draw. 1 includes the plate and canopy. 2 omits only the plate.
    int compare = std::clamp(int(number(9, 0)), 0, 2);
    double yaw = rad(number(2, 0)), pitch = rad(number(3, -13)), fov = rad(number(4, 21));
    Axes axes = orientation(yaw, pitch);
    V3 centre{0, .574, 1.356};
    V3 origin = frames ? eye : centre - axes.forward * .740;
    Camera camera{{0, 0, 1250}, axes, fov, .035};
    Light light{orientation(rad(number(6, -145)), rad(number(7, 33))).forward, 12};
    State state{pack(-origin, 1)};
    const VkExtent2D size = frames ? VkExtent2D{1920, 1080} : VkExtent2D{960, 960};
    Gpu gpu;
    gpu.open();
    Sky sky;
    sky.create(gpu);
    Uniforms lighting{sky.frame(camera, double(size.width) / size.height, light),
                      {{-2, -2, 1, 1}, {0, 0, 1250, 16}}};
    constexpr double inv = 1. / 15.75;
    V3 right = unit(cross(zenith, light.sun), east);
    lighting.wingCentre = state.origin;
    lighting.lightX = pack(right * inv, inv);
    lighting.lightY = pack(cross(light.sun, right) * (-inv));
    Buffer uniforms, mesh, copy;
    uniforms.create(gpu, sizeof(lighting), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    std::memcpy(uniforms.ptr, &lighting, sizeof(lighting));
    Builder b;
    sights(b);
    uint32_t opaque = b.inside = b.indices.size();
    if (compare) {
        b.glazing();
    }
    if (compare != 2) {
        sightsGlass(b);
    }
    VkDeviceSize offset = b.vertices.size() * sizeof(Vertex);
    uploadAircraftLight(gpu, b, mesh);
    auto vertices = storage(mesh);
    vertices.buffer.range = offset;
    auto scene = uniform(uniforms, sizeof(lighting));
    scene.stride = 0;
    Image lettering, depth, hdr, result, blank, surroundings, paint, wear;
    GlassWear(0x8a4c02).upload(gpu, wear);
    blank.create(gpu, {1024, 1024}, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    // Constant neutral room. No terrain, clouds or external airframe.
    F4 wall = pack(lighting.sky.ambient.xyz(), 1);
    surroundings.upload(gpu, {1, 1}, VK_FORMAT_R32G32B32A32_SFLOAT, &wall, sizeof(wall));
    loadMaterial(gpu, paint, "assets/enamel.mat.zst");
    Lettering labels;
    lettering.upload(gpu, {labels.width, labels.width}, VK_FORMAT_R8G8B8A8_UNORM,
                     labels.atlas.data(), labels.atlas.size() * sizeof(Lettering::Ink),
                     labels.levels);
    depth.create(gpu, size, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                   VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    result.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    auto env = texture(sky.view, gpu.linear);
    auto type = texture(lettering, gpu.linear);
    auto inputs = {scene,
                   vertices,
                   env,
                   env,
                   texture(blank, gpu.nearest),
                   env,
                   type,
                   texture(paint, gpu.repeat),
                   texture(surroundings, gpu.linear),
                   slot(11, type),
                   slot(14, texture(surroundings, gpu.nearest)),
                   slot(18, texture(wear, gpu.repeat))};
    Raster mode{hdr.format};
    Pass hardware, glassPass, baseline, show;
    hardware.graphics(gpu, "wyvern.vert", "cockpit.frag", mode, inputs, sizeof(State));
    mode.cull = VK_CULL_MODE_NONE;
    mode.writeDepth = false;
    mode.blend = true;
    glassPass.graphics(gpu, "glazing.vert", "glazing.frag", mode, inputs, sizeof(State));
    if (compare) {
        baseline.graphics(gpu, "glazing.vert", "../sights-exterior/shaders/glazing.frag", mode,
                          inputs, sizeof(State));
    }
    show.compute(gpu, "print.comp", {scene, texture(hdr, gpu.linear), output(result)});
    VkClearColorValue background{{.18f, .18f, .18f, 1.f}};
    auto draw = [&](VkCommandBuffer cmd, Frame *timer, bool reverse = false) {
        hdr.transition(cmd, copyTo);
        vkCmdClearColorImage(cmd, hdr.handle, copyTo.layout, &background, 1, &hdr.range);
        beginDrawing(cmd, &hdr, &depth, true);
        vkCmdBindIndexBuffer(cmd, mesh.handle, offset, VK_INDEX_TYPE_UINT32);
        measure(timer, "clear");
        hardware.bind(cmd, 0, &state);
        vkCmdDrawIndexed(cmd, opaque, 1, 0, 0, 0);
        measure(timer, "hardware");
        // The individual plate can fall under timestamp resolution.
        // Repeat on the same target only after capturing one true sample.
        auto layer = [&](bool original) {
            (original ? baseline : glassPass).bind(cmd, 0, &state);
            vkCmdDrawIndexed(cmd, b.indices.size() - opaque, timer ? repeats : 1, opaque, 0, 0);
            measure(timer, original ? "exterior" : "local");
        };
        // Alternate ordering to balance the work in flight at each mark.
        layer(reverse);
        if (compare && timer) {
            layer(!reverse);
        }
        vkCmdEndRendering(cmd);
    };
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    sky.draw(cmd, lighting.sky);
    beginDrawing(cmd, nullptr, &blank, true);
    vkCmdEndRendering(cmd);
    blank.transition(cmd, sampled);
    draw(cmd, nullptr);
    hdr.transition(cmd, sampled);
    result.transition(cmd, storeOnly);
    show.bind(cmd, 0);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    result.readback(cmd, copy);
    gpu.finish(cmd);
    savePng(argv[1], size, copy);
    if (!frames) {
        return 0;
    }
    Frames queue;
    queue.create(gpu);
    std::vector<double> solid, clear, both, exterior, differences;
    constexpr int warmup = 48;
    auto collect = [&](const Times &t) {
        if (t.count != (compare ? 4u : 3u)) {
            throw std::runtime_error("No GPU timestamps");
        }
        solid.push_back(t.ms[1] * 1000);
        int local = !std::strcmp(t.names[2], "local") ? 2 : 3;
        clear.push_back(t.ms[local] * 1000 / repeats);
        if (compare) {
            exterior.push_back(t.ms[5 - local] * 1000 / repeats);
            differences.push_back(clear.back() - exterior.back());
        } else {
            both.push_back((t.ms[1] + t.ms[2]) * 1000);
        }
    };
    for (int i = 0; i < warmup + frames; ++i) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        if (i >= warmup + int(framesInFlight)) {
            collect(slot.report);
        }
        draw(slot.begin(), &slot, compare && (i % 2));
        slot.submit();
    }
    queue.drain();
    int last = warmup + frames;
    for (int i = last - std::min(int(framesInFlight), frames); i < last; ++i) {
        collect(queue.slots[i % framesInFlight].report);
    }
    report("Hardware", solid);
    if (compare) {
        printf("Paired glass · canopy %s plate\n", compare == 1 ? "with" : "without");
        report("Production", clear);
        report("Exterior-only", exterior);
        // After the hardware draw the first glass draw can overlap its
        // tail. Combine AB and BA before sorting the paired differences.
        std::vector<double> balanced;
        for (size_t i = 1; i < differences.size(); i += 2) {
            balanced.push_back(.5 * (differences[i - 1] + differences[i]));
        }
        if (!balanced.empty()) {
            report("Mean AB/BA difference", balanced);
        }
        return 0;
    }
    if (repeats > 1) {
        printf("Repeated plate instances per batch · %u\n", repeats);
    }
    report("Plate per instance", clear);
    report(repeats == 1 ? "Pair" : "Hardware + plate batch", both);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
