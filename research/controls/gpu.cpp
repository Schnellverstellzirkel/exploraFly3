#include "camera.hpp"
#include "cockpit.hpp"
#include "frames.hpp"
#include "lettering.hpp"
#include "png.hpp"
#include "rotation.hpp"
#include <bit>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct State {
    F4 origin, x, y, z, controls, rotors, instruments, engine;
};

static_assert(sizeof(State) == 128);

struct Parameters {
    F4 controls, rotors, origin;
    uint32_t count, offset;
};

struct Result {
    F4 point, normal;
};

void probe(const Gpu &gpu, const Builder &b) {
    constexpr uint32_t rows = 25;
    uint32_t count = b.vertices.size();
    Buffer mesh, data;
    mesh.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, b.vertices.data(), sizeof(Vertex) * count);
    data.create(gpu, sizeof(Result) * count * rows, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass check;
    check.compute(gpu, "controls-pose.comp", {storage(mesh), storage(data)}, sizeof(Parameters));
    auto cmd = gpu.begin();
    std::array<Parameters, rows> cases{};
    for (uint32_t j = 0; j < rows; ++j) {
        float x = int(j % 5) * .5f - 1.f, y = int(j / 5) * .5f - 1.f;
        float z = int((j + j / 5) % 5) * .5f - 1.f, power = int((j + j / 5 * 2) % 5) * .25f;
        auto &p = cases[j];
        // Oppose engine output to the actual lever command and alternate
        // interior and exterior cameras. A lagged hand fails this probe.
        p = {{x, y, z, 0},
             {0, 0, 0, 1 - power},
             {0, 0, 0, (j % 2 ? 1.f : -1.f) * (1 + power)},
             count,
             j * count};
        check.bind(cmd, 0, &p);
        vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
    }
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);

    double dp = 0., dn = 0.;
    auto rotation = [](double x, double y, double radius) {
        V3 axis{-y, x, 0};
        return spin(unit(axis) * std::asin(fly::length(axis) / radius));
    };
    for (auto &p : cases) {
        auto &c = p.controls;
        Rotation column = rotation(.072 * c.y, -.068 * c.x, .6);
        Rotation lever = rotation(0, .077 * (1 - 2 * p.rotors.w), .14);
        for (size_t j = 0; j < count; ++j) {
            auto &v = b.vertices[j];
            V3 q = v.point.xyz(), n = v.normal.xyz();
            auto turn = [&](V3 centre, Rotation r) {
                q = centre + r * (q - centre);
                n = r * n;
            };
            if (v.param.z == 3) {
                turn({0, .145, .497}, column);
            }
            if (v.param.z == 4) {
                turn({-.292, .056, .862}, lever);
            }
            if (v.param.z == 5) {
                q.y += std::copysign(.053, q.x) * c.z;
            }
            auto got = static_cast<Result *>(data.ptr)[p.offset + j];
            double d = fly::length(q - got.point.xyz()), a = fly::length(n - got.normal.xyz());
            if (!(d < 5.e-7 && a < 5.e-7)) {
                throw std::runtime_error("control motion outside expected transform");
            }
            if (v.param.z == 4 &&
                (q.x < -.344 || q.x > -.221 || q.y < -.078 || q.y > .205 || q.z < .85)) {
                throw std::runtime_error("throttle beyond assigned motion envelope");
            }
            if (v.param.z == 3 && (q.y < .006 || q.y > .37 || std::abs(q.x) > .123)) {
                throw std::runtime_error("stick beyond assigned motion envelope");
            }
            dp = std::max(dp, d);
            dn = std::max(dn, a);
        }
    }
    std::printf("GPU motion · %d × %d vertices · max position %.3f µm · max normal Δ %.3g\n", rows,
                count, 1.e6 * dp, dn);
}

struct Study {
    const char *name;
    V3 target;
    double yaw, pitch, range, fov;
    F4 control;
    float power;
};

constexpr Study views[]{{"eye", eye, 0, -6.5, 0, 65, {}, .5},
                        {"down", eye, -10, -57, 0, 50, {}, .5},
                        {"column", {0, .145, 1.052}, -23, -15, .55, 37, {}, .5},
                        {"pedals", {.13, .552, .438}, -9, -16, .42, 34, {0, 0, 1, 0}, .5},
                        {"idle", {-.292, .043, .930}, -62, -37, .5, 34, {1, 1, -1, 0}, 0},
                        {"power", {-.292, .043, .930}, -62, -37, .5, 34, {-1, -1, 1, 0}, 1},
                        {"push", eye, 0, -54, 0, 50, {-1, 1, 1, 0}, 1},
                        {"pull", eye, 0, -54, 0, 50, {1, -1, -1, 0}, 0}};

struct Rig {
    Image color, depth, atlas;
    Buffer mesh, scene, output;
    VkDeviceSize first{};
    uint32_t count{};
    Pass pass;

    Rig(const Gpu &gpu, const Builder &b, VkExtent2D extent) {
        first = b.vertices.size() * sizeof(Vertex);
        count = b.indices.size();
        // The shipping shader now decodes a packed visibility and first
        // moment. Give this diagnostic view just the builder's visibility
        // and a zero directional term. Native images use the actual bake.
        auto inspected = b.vertices;
        for (auto &v : inspected) {
            uint32_t visibility = uint32_t(std::lround(255 * v.normal.w));
            v.normal.w = std::bit_cast<float>(0x40808000u | visibility);
        }
        mesh.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    inspected.data(), first, b.indices.data(), sizeof(uint32_t) * count);
        Binding vertices = storage(mesh);
        vertices.buffer.range = first;
        scene.create(gpu, 2 * 1024, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        std::memset(scene.ptr, 0, scene.size);
        output.create(gpu, 4ULL * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      true);
        color.create(gpu, extent, VK_FORMAT_R8G8B8A8_UNORM,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        Lettering lettering;
        atlas.upload(gpu, {lettering.width, lettering.width}, VK_FORMAT_R8G8B8A8_UNORM,
                     lettering.atlas.data(), lettering.atlas.size() * sizeof(Lettering::Ink),
                     lettering.levels);
        pass.graphics(gpu, "wyvern.vert", "controls-study.frag", {color.format},
                      {uniform(scene, 1024), vertices, slot(6, texture(atlas, gpu.linear))},
                      sizeof(State));
    }

    State state(const Study &v) {
        auto axes = orientation(rad(v.yaw), rad(v.pitch));
        auto camera = Camera{{}, axes, rad(v.fov), .035};
        auto lens = camera.lens(double(color.extent.width) / color.extent.height);
        std::memcpy(scene.ptr, &lens, sizeof(Lens));
        return {pack(axes.forward * v.range - v.target, 1 + v.power),
                pack(east),
                pack(north),
                pack(zenith),
                v.control,
                {0, 0, 0, .5},
                {},
                {}};
    }

    void clear(VkCommandBuffer cmd) {
        color.transition(cmd, copyTo);
        VkClearColorValue background{{.355f, .39f, .42f, 1.f}};
        vkCmdClearColorImage(cmd, color.handle, copyTo.layout, &background, 1, &color.range);
    }

    void draw(VkCommandBuffer cmd, const State &p, uint32_t n) {
        beginDrawing(cmd, &color, &depth, true);
        vkCmdBindIndexBuffer(cmd, mesh.handle, first, VK_INDEX_TYPE_UINT32);
        pass.bind(cmd, 0, &p);
        vkCmdDrawIndexed(cmd, n, 1, 0, 0, 0);
        vkCmdEndRendering(cmd);
    }

    void render(const Gpu &gpu, std::string prefix) {
        for (auto &v : views) {
            auto p = state(v);
            auto cmd = gpu.begin();
            clear(cmd);
            draw(cmd, p, count);
            color.readback(cmd, output);
            gpu.finish(cmd);
            savePng((prefix + v.name + ".png").c_str(), color.extent, output);
        }
    }
};
} // namespace

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    std::printf("%s\n", gpu.properties.deviceName);
    Builder b;
    controls(b);
    probe(gpu, b);
    if (argc > 1) {
        Rig rig(gpu, b, {1280, 720});
        rig.render(gpu, argv[1]);
    }
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
