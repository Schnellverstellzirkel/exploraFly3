// Compare the absolute response across actual branch levels and the stand.
// Isolated crowns exclude ground, neighbour shadows and the atmosphere.
#include "branches.hpp"
#include "pass.hpp"
#include "space.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;
using namespace fly::branches;

namespace {
constexpr int tile = 128;
constexpr VkExtent2D extent{tile * variants, tile * speciesCount};

struct Reading {
    _Float16 x, y, z, w;
};

struct Lab {
    F4 right, up, v, l;
};

struct Measurement {
    int count{};
    double direct{}, sky{}, stand{}, diffuse{};

    void add(F4 x) {
        if (!std::isfinite(x.x + x.y + x.z + x.w) || std::min({x.x, x.y, x.z, x.w}) < 0) {
            throw std::runtime_error("Invalid radiance");
        }
        ++count;
        direct += x.x;
        sky += x.y;
        stand += x.z;
        diffuse += x.w;
    }
};

struct Experiment {
    const Library &lib;
    Gpu gpu;
    Buffer model, readings;
    Image atlas, color, depth;
    Pass pass;
    VkDeviceSize first;

    explicit Experiment(const Library &data) : lib(data) {
        gpu.open();
        first = lib.vertices.size() * sizeof(Vertex);
        model.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     lib.vertices.data(), first, lib.indices.data(), 2 * lib.indices.size());
        atlas.upload(gpu, {lib.width, lib.width}, VK_FORMAT_R8G8B8A8_UNORM, lib.atlas.data(),
                     lib.atlas.size(), lib.mips);
        color.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        readings.create(gpu, extent.width * extent.height * sizeof(Reading),
                        VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        Binding vertices = storage(model);
        vertices.buffer.range = first;
        pass.graphics(gpu, "botanicslod.vert", "botanicslod.frag",
                      {color.format, depth.format, VK_CULL_MODE_NONE},
                      {vertices, texture(atlas, gpu.linear)}, sizeof(Lab));
    }

    void collect(int level, const Lab &lab, Measurement *summary) {
        auto cmd = gpu.begin();
        beginDrawing(cmd, &color, &depth, true);
        VkClearAttachment clear{VK_IMAGE_ASPECT_COLOR_BIT};
        VkClearRect full{{{}, extent}, 0, 1};
        vkCmdClearAttachments(cmd, 1, &clear, 1, &full);
        pass.bind(cmd, 0, &lab);
        vkCmdBindIndexBuffer(cmd, model.handle, first, VK_INDEX_TYPE_UINT16);
        for (int s = 0; s < speciesCount; ++s) {
            for (int j = 0; j < variants; ++j) {
                auto d = lib.draw[s][j][level];
                VkViewport target{float(j * tile), float(s * tile), tile, tile, 0, 1};
                VkRect2D clip{{j * tile, s * tile}, {tile, tile}};
                vkCmdSetViewport(cmd, 0, 1, &target);
                vkCmdSetScissor(cmd, 0, 1, &clip);
                vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, int(d.firstVertex), s);
            }
        }
        vkCmdEndRendering(cmd);
        color.readback(cmd, readings);
        gpu.finish(cmd);
        auto pixels = static_cast<Reading *>(readings.ptr);
        constexpr int perSpecies = tile * extent.width;
        for (int i = 0; i < speciesCount * perSpecies; ++i) {
            auto p = pixels[i];
            if (p.w != 0) {
                summary[i / perSpecies].add({p.x, p.y, p.z, p.w});
            }
        }
    }

    void compare(double sza, double vza, double azimuth) {
        Measurement samples[levels][speciesCount]{};
        for (int i = 0; i < 6; ++i) {
            auto basis = orientation(rad(i * 60 + azimuth), rad(90 - vza));
            auto sun = orientation(rad(i * 60), rad(90 - sza));
            Lab lab{pack(basis.right, 4.6), pack(basis.up, 4.6 + 9 * std::sin(rad(vza))),
                    pack(basis.forward), pack(sun.forward)};
            for (int k = 0; k < levels; ++k) {
                collect(k, lab, samples[k]);
            }
        }
        for (int s = 0; s < speciesCount; ++s) {
            auto &a = samples[0][s];
            if (!a.count) {
                throw std::runtime_error("Missing crown sample");
            }
            double sun = std::cos(rad(sza));
            std::printf("%5.1f %5.1f %5.1f %d   %.5f %.5f    %.5f %.5f", sza, vza, azimuth, s,
                        a.direct / (a.count * sun), a.sky / a.count, a.stand / (a.count * sun),
                        a.diffuse / a.count);
            for (int k = 1; k < levels; ++k) {
                auto &b = samples[k][s];
                if (!b.count) {
                    throw std::runtime_error("Missing LOD sample");
                }
                std::printf("    %.3f %.3f", b.direct * a.count / (a.direct * b.count),
                            b.sky * a.count / (a.sky * b.count));
            }
            puts("");
        }
    }
};
} // namespace

int main() try {
    auto library = build();
    Experiment lab(library);
    puts(" SZA   VZA   RAA  sp   crown sun/sky      stand sun/sky     L1/L0 sun/sky    L2/L0 "
         "sun/sky");
    lab.compare(43., 0., 0.);
    lab.compare(36.6, 37.23, 19.79);
    lab.compare(36.6, 56.71, 23.43);
    lab.compare(43., 43., 0.);
    lab.compare(43., 65., 90.);
    lab.compare(43., 65., 180.);
    lab.compare(75., 75., 180.);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
