// Smoke-test the production water passes without world assets. In
// particular the test need not bake an aircraft just to test a 32² lake.
#include "scene.hpp"
#include "waterfield.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>

namespace {
using namespace fly;
constexpr VkExtent2D dim{32, 32};
constexpr size_t pixels = dim.width * dim.height;
constexpr auto rgba = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr auto readable =
    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

void solid(const Gpu &gpu, Image &image, float value) {
    image.create(gpu, {2, 2}, rgba, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1,
                 2);
    auto cmd = gpu.begin();
    image.transition(cmd, copyTo);
    VkClearColorValue colour{{value, value, value, value}};
    vkCmdClearColorImage(cmd, image.handle, copyTo.layout, &colour, 1, &image.range);
    image.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    Image heights, lakes, environment, air, transmission, result, crestZ, mirror, mirrorZ;
    std::array<uint16_t, pixels> bed;
    bed.fill(2020);
    std::array<uint8_t, pixels> zero{};
    std::array<F4, pixels> sky;
    sky.fill({.03f, .05f, .09f, 65000.f});
    heights.upload(gpu, dim, VK_FORMAT_R16_UNORM, bed.data(), sizeof bed);
    lakes.upload(gpu, dim, VK_FORMAT_R8_UNORM, zero.data(), sizeof zero);
    environment.upload(gpu, dim, VK_FORMAT_R32G32B32A32_SFLOAT, sky.data(), sizeof sky);
    solid(gpu, air, 0.);
    solid(gpu, transmission, 1.);
    result.create(gpu, dim, rgba, readable);
    mirror.create(gpu, dim, rgba, readable, 4);
    Mip levels[4];
    crestZ.create(gpu, dim, VK_FORMAT_D32_SFLOAT,
                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

    water::Basins basins;
    basins.create(gpu, heights, lakes);
    water::Spectrum source;
    source.build({});
    water::Waves waves;
    waves.create(gpu, source);
    water::Filters filters;
    filters.create(gpu, waves.surface);
    Camera camera{{0., 0., 12.}, orientation(rad(12.), rad(-44.)), rad(53.)};
    Uniforms scene{};
    scene.sky.lens = camera.lens(1.);
    scene.sky.sun = pack(orientation(rad(12.), rad(44.)).forward, .012);
    scene.sky.direct = {.85f, .81f, .75f, -.002f};
    scene.sky.ambient = {.014f, .02f, .04f, 12.f};
    scene.grid = {{16, 16, 1.f / 32.f, 1.f / 32.f}, {0, 0, 12, 10}};
    scene.options = {0, 0, 0, 1};
    scene.weather = {0, 0, 2200, 0};
    scene.mirrorLens = reflectionOf(camera).lens(1.);
    scene.breeze = pack(source.breeze.direction * source.breeze.speed);
    // A clipped rectangle in front of a wet-only surface. The real sky
    // behind it must survive in every pixel outside the rectangle.
    std::array<float, pixels> wall{};
    for (unsigned y = 0; y < 16; ++y) {
        for (unsigned x = 10; x < 22; ++x) {
            wall[y * dim.width + x] = scene.mirrorLens.forward.w / 28.f;
        }
    }
    mirrorZ.upload(gpu, dim, VK_FORMAT_R32_SFLOAT, wall.data(), sizeof wall);
    for (int i = 0; i < water::bands; ++i) {
        double theta = water::rotation[i];
        scene.waves[i] = pack({std::cos(theta), std::sin(theta), 1. / water::lengthScale[i]},
                              source.energy[i].slope2);
    }

    Buffer data, lanes, indices, copy;
    data.create(gpu, sceneStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    std::memcpy(data.ptr, &scene, sizeof scene);
    lanes.create(gpu, 819200, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    std::memset(lanes.ptr, 0, lanes.size);
    const uint16_t triangle[] = {0, 16, 288, 0, 288, 272};
    indices.upload(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, triangle, sizeof triangle);
    copy.create(gpu, pixels * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto inputs = uniform(data, sceneStride);
    auto black = texture(lakes, gpu.nearest);
    auto white = texture(environment, gpu.linear);
    auto array = texture(filters.map, gpu.repeat);
    auto coast = slot(22, texture(basins.coast, gpu.linear));
    auto optics = slot(24, texture(basins.optics, gpu.linear));
    Pass crests, reflection, shade;
    crests.graphics(gpu, "crests.vert", nullptr, {}, {inputs, array, coast, optics});
    reflection.compute(gpu, "mirror.comp",
                       {inputs,
                        texture(mirrorZ, gpu.nearest),
                        white,
                        texture(heights, gpu.linear),
                        levels[0].target(mirror, 0),
                        black,
                        white,
                        white,
                        levels[1].target(mirror, 1),
                        levels[2].target(mirror, 2),
                        levels[3].target(mirror, 3),
                        slot(13, white),
                        slot(14, black),
                        slot(15, texture(air, gpu.linear)),
                        slot(16, texture(air, gpu.linear)),
                        slot(17, black),
                        slot(18, black),
                        slot(19, array),
                        slot(20, array),
                        slot(21, storage(lanes)),
                        coast,
                        slot(23, black),
                        optics,
                        slot(28, storage(lanes)),
                        slot(30, storage(lanes)),
                        slot(37, black),
                        slot(38, black)},
                       sizeof(float));
    shade.compute(gpu, "land.comp",
                  {inputs,
                   black,
                   white,
                   texture(heights, gpu.linear),
                   output(result),
                   black,
                   white,
                   white,
                   texture(air, gpu.linear),
                   texture(transmission, gpu.linear),
                   texture(mirror, gpu.linear),
                   array,
                   texture(crestZ, gpu.nearest),
                   black,
                   black,
                   slot(15, array),
                   slot(16, white),
                   slot(17, black),
                   slot(20, black),
                   slot(21, black),
                   coast,
                   slot(23, array),
                   optics,
                   slot(25, array),
                   slot(26, storage(lanes)),
                   slot(27, black),
                   slot(28, storage(lanes)),
                   slot(29, array),
                   slot(30, storage(lanes)),
                   slot(37, black),
                   slot(38, black),
                   slot(31, black),
                   slot(32, black),
                   slot(33, black),
                   slot(34, black),
                   slot(35, black),
                   slot(36, black)},
                  2 * sizeof(float));
    auto reflect = [&](VkCommandBuffer commands) {
        mirror.transition(commands, storeOnly);
        const float density = 168.f;
        reflection.bind(commands, 0, &density);
        vkCmdDispatch(commands, 4, 4, 1);
    };
    auto cmd = gpu.begin();
    waves.transform(cmd, 0.);
    filters.update(cmd);
    beginDrawing(cmd, nullptr, &crestZ, true);
    crests.bind(cmd, 0);
    vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, 6, 32, 0, 0, 128);
    vkCmdEndRendering(cmd);
    crestZ.transition(cmd, sampled);
    reflect(cmd);
    mirror.transition(cmd, sampled);
    result.transition(cmd, storeOnly);
    float meshLimits[2]{168.f, 144.f};
    shade.bind(cmd, 0, meshLimits);
    vkCmdDispatch(cmd, 4, 4, 1);
    result.readback(cmd, copy);
    gpu.finish(cmd);
    auto samples = static_cast<const _Float16 *>(copy.ptr);
    V3 total{};
    double peak = 0.;
    for (int i = 0; i < int(pixels); i++) {
        auto p = samples + 4 * i;
        if (!std::isfinite(double(p[0]) + p[1] + p[2]) || !(p[3] > 0. && p[3] < 100.)) {
            return 1;
        }
        total += V3{p[0], p[1], p[2]};
        peak = std::max(peak, double(p[1]));
    }
    V3 mean = total / double(pixels);
    std::printf("32x32 water linear RGB %.5f %.5f %.5f, peak green %.5f\n", mean.x, mean.y, mean.z,
                peak);
    auto verify = gpu.begin();
    mirror.readback(verify, copy);
    gpu.finish(verify);
    std::array<_Float16, pixels * 4> observed;
    std::memcpy(observed.data(), samples, sizeof observed);

    // Direction-dependent scattering changes even a constant sky lookup.
    // Repeat the same dispatch without the wall to isolate any leakage.
    auto clear = gpu.begin();
    VkClearColorValue empty{};
    mirrorZ.transition(clear, copyTo);
    vkCmdClearColorImage(clear, mirrorZ.handle, copyTo.layout, &empty, 1, &mirrorZ.range);
    mirrorZ.transition(clear, sampled);
    reflect(clear);
    mirror.readback(clear, copy);
    gpu.finish(clear);
    for (unsigned i = 0; i < pixels; ++i) {
        auto p = observed.data() + 4 * i;
        auto skyPixel = samples + 4 * i;
        if (!std::isfinite(double(p[0]) + p[1] + p[2] + p[3]) ||
            !std::isfinite(double(skyPixel[0]) + skyPixel[1] + skyPixel[2] + skyPixel[3]) ||
            !(skyPixel[1] > 0. && skyPixel[3] > 64000.)) {
            std::fprintf(stderr, "Invalid mirror sample at (%u,%u)\n", i % dim.width, i / dim.width);
            return 1;
        }
        // Every untouched ray must preserve all four channels. Also require
        // the intended geometry to be present so a missing wall cannot pass.
        bool valid = wall[i] == 0.f ? std::equal(p, p + 4, skyPixel) : p[3] > 27. && p[3] < 40.;
        if (!valid) {
            std::fprintf(stderr, "Incorrect mirror visibility at (%u,%u)\n", i % dim.width,
                         i / dim.width);
            return 1;
        }
    }
    return mean.z > 0. && mean.y > 0. && peak > mean.y ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
