#include "cockpit_faces.cpp"
#include "pass.hpp"
#include "space.hpp"
#include <cstdio>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct Score {
    double sum = 0., miss = 0., ink = 0., bias = 0.;
    size_t n = 0, cores = 0;

    void add(double value, double expected) {
        if (!std::isfinite(value) || value < 0. || value > 1.) {
            throw std::runtime_error("invalid coverage");
        }
        sum += (value - expected) * (value - expected);
        bias += value - expected;
        ink += expected;
        if (expected > .50) {
            ++cores;
            miss += value < .24;
        }
        ++n;
    }

    void report(const char *nme, int bank, int zoom) const {
        printf("%s,%s,%d,%zu,%.9g,%.9g,%.9g\n", nme, bank ? "small" : "large", zoom, n,
               std::sqrt(sum / n), bias / ink, miss / cores);
    }
};

void barrier(VkCommandBuffer cmd) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    Lettering font;
    Faces chart(font), reference(font);
    reference.atlas.resize(4 * 1024 * 1024);
    Image scales, type;
    type.upload(gpu, {font.width, font.width}, VK_FORMAT_R8G8B8A8_UNORM, font.atlas.data(),
                font.atlas.size() * sizeof(Lettering::Ink), font.levels);
    scales.upload(gpu, {chart.width, chart.height}, VK_FORMAT_R8G8B8A8_UNORM, chart.atlas.data(),
                  chart.atlas.size(), chart.levels);
    Buffer copy;
    copy.create(gpu, sizeof(F4) * 1024 * 1024, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto *data = static_cast<F4 *>(copy.ptr);
    Pass shader;
    shader.compute(
        gpu, "dial-print.comp",
        {storage(copy), slot(6, texture(type, gpu.linear)), slot(11, texture(scales, gpu.linear))},
        16);
    Score score[2][4][2];
    for (int id = 0; id <= undercarriage; ++id) {
        if (id == standby) {
            continue;
        }
        // Re-run the floating point print program at 1024 squared.
        // This path uses no quantized commands, GPU glyph sampling or bins.
        std::fill(reference.atlas.begin(), reference.atlas.end(), 0);
        Print full(reference, font, id);
        full.figures = chart.atlas.data();
        full.pixels = reference.atlas.data();
        full.scale = 464;
        full.side = 1024;
        full.draw(Face(id));
        int group = id < 8 ? 0 : 1;
        for (int z = 1; z <= 2 + group; ++z) {
            int zoom = 1 << z, step = (4 << group) / zoom, size = 1024 / step;
            int args[] = {id, zoom, step, size};
            auto cmd = gpu.begin();
            shader.bind(cmd, 0, args);
            vkCmdDispatch(cmd, size / 8, size / 8, 1);
            barrier(cmd);
            gpu.finish(cmd);
            for (int y = 16 / step; y < 1008 / step; ++y) {
                for (int x = 16 / step; x < 1008 / step; ++x) {
                    F4 p = data[size * y + x];
                    for (int ch = 0; ch < 2; ++ch) {
                        int sum = 0;
                        for (int j = 0; j < step; ++j) {
                            for (int i = 0; i < step; ++i) {
                                sum += full.pixels[4 * (1024 * (step * y + j) + step * x + i) + ch];
                            }
                        }
                        double expected = sum / (255. * step * step);
                        score[group][z][0].add(ch ? p.y : p.x, expected);
                        score[group][z][1].add(ch ? p.w : p.z, expected);
                    }
                }
            }
        }
    }
    puts("method,bank,magnification,pixels,rms,energyBias,coreMiss");
    for (int group = 0; group <= 1; ++group) {
        for (int z = 1; z <= 2 + group; ++z) {
            auto &a = score[group][z];
            a[0].report("bilinear", group, 1 << z);
            a[1].report("strokes", group, 1 << z);
            if (a[1].sum >= a[0].sum * .5) {
                return 1;
            }
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
