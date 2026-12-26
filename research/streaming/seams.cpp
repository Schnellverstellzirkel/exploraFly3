// Probe real cross-region rays at full map dimensions. Each run binds at
// most one strip of the six-tile atlas. No 12288 x 8192 image is allocated.
#include "truth.hpp"
#include <array>
#include <cstdio>
#include <cstring>

using namespace fly;
using truth::Disc;
using truth::Field;

namespace {
constexpr int band = 257;
constexpr int half = band / 2;
constexpr unsigned tile = gridSide;

struct Cuts {
    Field rows[2];
    Field columns[3];

    void load(char **paths) {
        for (auto &row : rows) {
            row = {{3 * tile, band}, Heights(3 * tile * band)};
        }
        for (auto &col : columns) {
            col = {{band, 2 * tile}, Heights(2 * tile * band)};
        }
        for (int i = 0; i < 6; i++) {
            auto h = loadHeights(paths[i]);
            uint16_t perimeter = 0;
            for (int j = 0; j < 3; j++) {
                for (int k = 0; k < gridSide; k++) {
                    auto a = j, b = gridSide - 1 - j;
                    perimeter = std::max({perimeter, h[k * tile + a], h[k * tile + b],
                                          h[a * tile + k], h[b * tile + k]});
                }
            }
            printf("%s outer three rings peak %.4f m\n", paths[i], altitude(perimeter));
            if (altitude(perimeter) >= 0.) {
                throw std::runtime_error("Exposed terrain at the map perimeter");
            }
            auto &row = rows[i / 3];
            auto &col = columns[i % 3];
            for (int k = 0; k < band; k++) {
                auto src = h.begin() + (tile / 2 - half + k) * tile;
                std::copy_n(src, tile, row.heights.begin() + k * 3 * tile + (i % 3) * tile);
            }
            for (int k = 0; k < gridSide; k++) {
                auto src = h.begin() + k * tile + tile / 2 - half;
                std::copy_n(src, band, col.heights.begin() + ((i / 3) * tile + k) * band);
            }
        }
        for (auto &row : rows) {
            row.measure();
        }
        for (auto &col : columns) {
            col.measure();
        }
    }
};

struct Params {
    GridFrame grid;
    F4 axis, mapping, sun;
};

struct Error {
    int count{}, shadowed{};
    double sum2{}, peak{};

    void add(double reference, float value) {
        if (!(value >= 0 && value <= 1 && std::isfinite(reference))) {
            throw std::runtime_error("Bad seam result");
        }
        auto d = value - reference;
        sum2 += d * d;
        peak = std::max(peak, std::abs(d));
        shadowed += reference < .5;
        count++;
    }

    void report(const char *label) const {
        printf("%s records %d, dark %d, visibility RMS %.7f, max %.7f\n", label, count, shadowed,
               std::sqrt(sum2 / std::max(1, count)), peak);
    }
};

void test(const Gpu &gpu, const Field &f, bool horizontal, Error &water, Error &air) {
    Image terrain;
    terrain.upload(gpu, f.dims, VK_FORMAT_R16_UNORM, f.heights.data(), 2 * f.heights.size());
    Shadow atlas;
    atlas.create(gpu, terrain);
    Buffer input, output;
    for (auto *b : {&input, &output}) {
        b->create(gpu, sizeof(F4) * 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    }
    Pass probe;
    probe.compute(gpu, "probe7.comp",
                  {texture(atlas.field, gpu.repeat), storage(input), storage(output)},
                  sizeof(Params));
    for (int sign : {-1, 1}) {
        double az = rad((horizontal ? 90. : 0.) + (sign < 0 ? 180. : 0.));
        for (double degrees : {1., 3., 15.}) {
            double pitch = rad(degrees);
            V3 sun = orientation(az, pitch).forward;
            Disc disc(az, pitch, 13);
            auto points = static_cast<F4 *>(input.ptr);
            for (int i = 0; i < 64; i++) {
                // All rays start on the side opposite the sun. Reaching a
                // blocker requires crossing through the next region.
                double join = (1 + (horizontal ? i / 32 : 0)) * tile - .5;
                double along = join - sign * (.25 + .75 * (i % 3));
                double across = half + (i % 32 - 16) * 1.5 + .125;
                points[i] =
                    pack({horizontal ? along : across, horizontal ? across : along, (i % 2) * 80.});
            }
            auto cmd = gpu.begin();
            atlas.update(cmd, sun);
            Params cfg{
                {{0, 0, 1.f / f.dims.width, 1.f / f.dims.height}, {0, 0, 0, float(gridStep)}},
                atlas.sweep.axis,
                {},
                pack(sun)};
            probe.bind(cmd, 0, &cfg);
            vkCmdDispatch(cmd, 1, 1, 1);
            VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.memoryBarrierCount = 1;
            dep.pMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(cmd, &dep);
            gpu.finish(cmd);
            auto values = static_cast<const F4 *>(output.ptr);
            for (int i = 0; i < 64; i++) {
                V3 point = points[i].xyz();
                if (f.at(point.x, point.y) > 0.) {
                    throw std::runtime_error("Seam receiver above sea level");
                }
                double ref = disc.visible(f, point);
                (point.z == 0 ? water : air).add(ref, values[i].y);
            }
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 8) {
        throw std::runtime_error("seams inspect|smoke|verify <six .efh files>");
    }
    Cuts cuts;
    cuts.load(argv + 2);
    if (!strcmp(argv[1], "inspect")) {
        return 0;
    }
    bool smoke = !strcmp(argv[1], "smoke");
    if (!smoke && strcmp(argv[1], "verify")) {
        throw std::runtime_error("Unknown seam mode");
    }
    Gpu gpu;
    gpu.open();
    Error water, air;
    if (smoke) {
        test(gpu, cuts.rows[0], true, water, air);
    } else {
        for (auto &row : cuts.rows) {
            test(gpu, row, true, water, air);
        }
        for (auto &col : cuts.columns) {
            test(gpu, col, false, water, air);
        }
    }
    water.report("water");
    air.report("air");
    return water.count == (smoke ? 192 : 960) && air.count == water.count ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
