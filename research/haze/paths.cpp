#include "views_lab.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace fly;

namespace {
using hazelab::configuration;

struct Parameters {
    uint32_t width, height, pitch, steps, reflected;
};

constexpr size_t floats = 4 * 16;
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 5) {
        throw std::runtime_error("haze VIEW OUTPUT_PREFIX [pixel_spacing=4 [steps=256]]");
    }
    auto view = configuration(argv[1]);
    std::string prefix = argv[2];
    unsigned pitch = argc > 3 ? std::atoi(argv[3]) : 4;
    unsigned steps = argc > 4 ? std::atoi(argv[4]) : 256;
    if (pitch < 2 || pitch > 64 || steps < 1 || steps > 4096) {
        throw std::runtime_error("Expected spacing 2..64, 1..4096 steps");
    }
    view.scene.temporal = false;
    Terrain field;
    field.load({&view.map, 1}, 1);

    Gpu gpu;
    gpu.open();
    Renderer r;
    r.create(gpu, field, view.extent);
    Buffer copy, records;
    auto cols = [&](unsigned pixels) { return (pixels + pitch - 1) / pitch; };
    size_t entries = size_t(cols(view.extent.width)) * cols(view.extent.height);
    copy.create(gpu, 4ull * view.extent.width * view.extent.height,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    records.create(gpu, entries * floats * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Image packedVolume;
    packedVolume.create(gpu, r.scatter.extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 48);
    Pass packer, probe;
    auto packedName = std::getenv("HAZE_PACKER");
    packer.compute(gpu, packedName ? packedName : "hazemistpack.comp",
                   {uniform(r.uniforms, r.uniforms.size / framesInFlight),
                    texture(r.sky.direct, gpu.linear), texture(r.sky.indirect, gpu.linear),
                    texture(r.shadow.field, gpu.repeat), output(packedVolume),
                    slot(6, texture(r.clouds.shade, gpu.repeat))});
    probe.compute(gpu, "hazepaths.comp",
                  {uniform(r.uniforms, r.uniforms.size / framesInFlight),
                   texture(r.depth, gpu.nearest), texture(r.hdr, gpu.nearest),
                   texture(r.scatter, gpu.linear), texture(r.through, gpu.linear),
                   texture(r.shadow.field, gpu.repeat), texture(r.clouds.shade, gpu.repeat),
                   texture(r.sky.direct, gpu.linear), texture(r.sky.indirect, gpu.linear),
                   texture(r.mirrorZ, gpu.nearest), texture(r.mirror, gpu.nearest),
                   texture(r.waterSky.view, gpu.linear), texture(r.lakeMask, gpu.linear),
                   storage(records), texture(packedVolume, gpu.linear)},
                  sizeof(Parameters));
    auto cmd = gpu.begin();
    r.record(cmd, 0, field, view.scene);
    if (r.depth.use.layout != sampled.layout) {
        r.depth.transition(cmd, sampled);
    }
    packedVolume.transition(cmd, storeOnly);
    packer.bind(cmd, 0);
    vkCmdDispatch(cmd, (packedVolume.extent.width + 7) / 8, (packedVolume.extent.height + 7) / 8,
                  1);
    packedVolume.transition(cmd, sampled);
    r.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng((prefix + ".png").c_str(), view.extent, copy);
    auto n = std::getenv("HAZE_SAMPLES");
    unsigned mirrorSamples = n ? std::clamp(std::atoi(n), 1, 256) : 4;
    for (unsigned reflected : {0u, mirrorSamples}) {
        auto [w, h] = reflected ? r.mirror.extent : view.extent;
        Parameters parameters{w, h, pitch, steps, reflected};
        auto count = size_t(cols(w)) * cols(h);
        cmd = gpu.begin();
        probe.bind(cmd, 0, &parameters);
        vkCmdDispatch(cmd, (cols(w) + 7) / 8, (cols(h) + 7) / 8, 1);
        gpu.finish(cmd);
        auto file = prefix + (reflected ? "-mirror.bin" : ".bin");
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char *>(&parameters), sizeof(parameters));
        out.write(static_cast<const char *>(records.ptr), count * floats * sizeof(float));
        if (!out) {
            throw std::runtime_error("Could not write " + file);
        }
        printf("%s %ux%u, %zu probes at %u steps · adapted from © Kartverket (CC BY 4.0)\n",
               file.c_str(), w, h, count, steps);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
