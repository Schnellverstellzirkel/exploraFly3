#include "cockpit.hpp"
#include "aircraftlight.hpp"
#include "frames.hpp"
#include "material.hpp"
#include "png.hpp"
#include "scene.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

using namespace fly;
namespace w = fly::wyvern;

namespace {
struct View {
    const char *name;
    double heading, pitch, fov;
    V3 eye = w::eye;
    double roll = 0.;
    bool calibrated = false;
};

constexpr View views[]{{"forward", 0., -6.5, 65.},
                       {"centre", 0., -39., 34.},
                       {"port", -65., -54., 48.},
                       {"starboard", 65., -54., 48.},
                       {"pedals", 0., -58., 56.}};

void stats(const char *label, std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    auto q = [&](double t) { return samples[size_t(t * (samples.size() - 1))] * 1000.; };
    std::printf("%-10s p50 %7.2f p95 %7.2f p99 %7.2f us   ", label, q(.5), q(.95), q(.99));
}
} // namespace

int main(int argc, char **argv) try {
    constexpr VkExtent2D dims{1920, 1080};
    Gpu gpu;
    gpu.open();
    std::printf("%s at %u x %u\n", gpu.properties.deviceName, dims.width, dims.height);
    if (!gpu.timerBits) {
        throw std::runtime_error("No GPU timestamp support");
    }
    w::Builder mesh, frameOnly;
    w::cockpitframe(frameOnly);
    bool assembled = argc > 2 && std::string_view(argv[2]) == "assembled";
    if (assembled) {
        mesh.cockpit();
    } else {
        mesh = frameOnly;
    }
    // Compare identical triangles in reverse order. No reversed copy is
    // kept or traversed in the production renderer.
    uint32_t count = mesh.indices.size();
    uint32_t prefix = count - frameOnly.indices.size();
    if (count < frameOnly.indices.size() ||
        !std::equal(frameOnly.indices.begin(), frameOnly.indices.end(),
                    mesh.indices.begin() + prefix, [&](uint32_t a, uint32_t b) {
                        return a + mesh.vertices.size() == b + frameOnly.vertices.size();
                    })) {
        throw std::runtime_error("Expected cockpitframe last in cockpit draw");
    }
    // A reference sort by distance to the eye trades vertex locality for
    // lower overdraw. Keep its extra indices and sorting out of production.
    std::vector<std::pair<double, uint32_t>> order;
    for (uint32_t i = prefix; i < count; i += 3) {
        V3 sum{};
        for (int j = 0; j < 3; ++j) {
            sum += mesh.vertices[mesh.indices[i + j]].point.xyz();
        }
        order.emplace_back(norm2(sum / 3. - w::eye), i);
    }
    std::sort(order.begin(), order.end());
    mesh.indices.reserve(count * 3);
    for (uint32_t i = 0; i < prefix; ++i) {
        mesh.indices.push_back(mesh.indices[i]);
    }
    for (uint32_t i = count; i > prefix; i -= 3) {
        for (int j = 0; j < 3; ++j) {
            mesh.indices.push_back(mesh.indices[i - 3 + j]);
        }
    }
    for (uint32_t i = 0; i < prefix; ++i) {
        mesh.indices.push_back(mesh.indices[i]);
    }
    for (auto item : order) {
        for (int j = 0; j < 3; ++j) {
            mesh.indices.push_back(mesh.indices[item.second + j]);
        }
    }
    Buffer geometry, scene, readback;
    constexpr VkDeviceSize stride = sceneStride;
    auto offset = sizeof(w::Vertex) * mesh.vertices.size();
    mesh.inside = count;
    w::uploadAircraftLight(gpu, mesh, geometry);
    scene.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    readback.create(gpu, 4ull * dims.width * dims.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Binding vertices = storage(geometry);
    vertices.buffer.range = offset;

    Sky sky;
    sky.create(gpu);
    Image shadow, map, paint, letters, scales, hdr, depth, final;
    loadMaterial(gpu, paint, "assets/enamel.mat.zst");
    w::Lettering font;
    w::Faces faces(font);
    letters.upload(gpu, {font.width, font.width}, VK_FORMAT_R8G8B8A8_UNORM, font.atlas.data(),
                   font.atlas.size() * sizeof(w::Lettering::Ink), font.levels);
    scales.upload(gpu, {faces.width, faces.height}, VK_FORMAT_R8G8B8A8_UNORM, faces.atlas.data(),
                  faces.atlas.size(), faces.levels);
    F4 zero{};
    shadow.upload(gpu, {1, 1}, VK_FORMAT_R32G32B32A32_SFLOAT, &zero, sizeof(zero));
    map.create(gpu, {1024, 1024}, VK_FORMAT_D32_SFLOAT,
               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    hdr.create(gpu, dims, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                   VK_IMAGE_USAGE_SAMPLED_BIT);
    depth.create(gpu, dims, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    final.create(gpu, dims, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    std::array<F4, 8> state{pack(-w::eye, 1), pack(east),       pack(north),      pack(zenith), {},
                            {0, 0, 1100, .5}, {115, 500, 1, 0}, {224, 0, 0, -500}};
    Pass caster, panel, display;
    caster.graphics(gpu, "wyvern.vert", nullptr, {.cull = VK_CULL_MODE_NONE},
                    {uniform(scene, stride), vertices}, sizeof(state));
    panel.graphics(gpu, "wyvern.vert", "cockpit.frag", {hdr.format},
                   {uniform(scene, stride), vertices, texture(sky.view, gpu.linear),
                    texture(shadow, gpu.linear), texture(map, gpu.nearest),
                    texture(shadow, gpu.linear), texture(letters, gpu.linear),
                    slot(7, texture(paint, gpu.repeat)), slot(8, texture(sky.view, gpu.linear)),
                    slot(11, texture(scales, gpu.linear)),
                    slot(14, texture(shadow, gpu.nearest))},
                   sizeof(state));
    display.compute(gpu, "print.comp",
                    {uniform(scene, stride), texture(hdr, gpu.linear), output(final)});
    Frame frame;
    frame.create(gpu, 0);
    std::vector<View> cameras(std::begin(views), std::end(views));
    if (argc > 3) {
        std::ifstream input(argv[3]);
        for (const char *name : {"fig1", "fig3"}) {
            View v{name};
            double f;
            if (!(input >> v.eye.x >> v.eye.y >> v.eye.z >> v.heading >> v.pitch >> v.roll >> f) ||
                !(f > 0.)) {
                throw std::runtime_error("Expected two camera fits from plates.py");
            }
            v.fov = 2. * std::atan(.5 * dims.height / f) / rad(1.);
            v.calibrated = true;
            cameras.push_back(v);
        }
    }
    for (auto v : cameras) {
        state[0] = pack(-v.eye, v.calibrated ? 2. : 1.5);
        Camera camera{
            {0, 0, 500.}, orientation(rad(v.heading), rad(v.pitch), rad(v.roll)), rad(v.fov), .035};
        V3 sun = orientation(rad(18), rad(64)).forward;
        Uniforms u{};
        u.sky = sky.frame(camera, 16. / 9., {sun, 12.});
        u.grid = {{0, 0, 1, 1}, {0, 0, 500, 10}};
        u.wingCentre = pack(-v.eye, 1.);
        auto x = unit(cross(zenith, sun));
        u.lightX = pack(x / 15.75, 1. / 15.75);
        u.lightY = pack(cross(sun, x) / -15.75);
        std::memcpy(scene.ptr, &u, sizeof(u));
        auto cast = [&](VkCommandBuffer cmd, int mode) {
            auto light = state;
            light[7].w = 1.f;
            beginDrawing(cmd, nullptr, &map, true);
            caster.bind(cmd, 0, light.data());
            vkCmdBindIndexBuffer(cmd, geometry.handle, offset, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, mode ? count : prefix, 1, mode > 1 ? (mode - 1) * count : 0, 0,
                             0);
            vkCmdEndRendering(cmd);
        };
        {
            auto cmd = gpu.begin();
            sky.draw(cmd, u.sky);
            cast(cmd, 1);
            map.transition(cmd, sampled);
            hdr.transition(cmd, copyTo);
            VkClearColorValue background{{.015f, .015f, .015f, 1.f}};
            vkCmdClearColorImage(cmd, hdr.handle, copyTo.layout, &background, 1, &hdr.range);
            gpu.finish(cmd);
        }
        auto draw = [&](VkCommandBuffer cmd, int mode) {
            beginDrawing(cmd, &hdr, &depth, true);
            panel.bind(cmd, 0, state.data());
            vkCmdBindIndexBuffer(cmd, geometry.handle, offset, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, mode ? count : prefix, 1, mode > 1 ? (mode - 1) * count : 0, 0,
                             0);
            vkCmdEndRendering(cmd);
        };
        auto measure = [&](auto stage, const char *label) {
            constexpr int modes = 4;
            std::array<std::vector<double>, modes> readings;
            constexpr int perBatch = 5 * modes;
            static_assert(perBatch <= maxMarks);
            for (int batch = -5; batch < 24; ++batch) {
                auto cmd = frame.begin();
                for (int j = 0; j < perBatch; ++j) {
                    stage(cmd, (j + batch + 2 * modes) % modes);
                    frame.mark("draw");
                }
                frame.submit();
                frame.wait();
                if (batch >= 0) {
                    for (int j = 0; j < perBatch; ++j) {
                        readings[(j + batch) % modes].push_back(frame.report.ms[j]);
                    }
                }
            }
            std::printf("%-10s ", label);
            stats(assembled ? "no tub" : "empty", readings[0]);
            stats("normal", readings[1]);
            stats("reverse", readings[2]);
            stats("sorted", readings[3]);
            std::printf("\n");
        };
        if (!v.calibrated) {
            measure(draw, v.name);
        }
        if (argc > 1) {
            auto cmd = gpu.begin();
            draw(cmd, 1);
            hdr.transition(cmd, sampled);
            final.transition(cmd, storeOnly);
            display.bind(cmd, 0);
            vkCmdDispatch(cmd, (dims.width + 7) / 8, (dims.height + 7) / 8, 1);
            final.readback(cmd, readback);
            gpu.finish(cmd);
            savePng((std::string(argv[1]) + "/" + v.name + ".png").c_str(), dims, readback);
        }
        // The aircraft-centred shadow projection does not depend on
        // the eye angles. Measure it once, separately from colour.
        if (v.name == views[0].name) {
            measure(cast, "shadow");
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
