#include "frames.hpp"
#include "lakes.hpp"
#include "relief.hpp"
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;

struct Params {
    Lens lens;
    GridFrame grid;
    F4 limits;
};

constexpr int runs = 240, warm = 60;
constexpr VkExtent2D extent{1920, 1080};
constexpr VkDeviceSize stride = 2 * maxPatches * sizeof(Patch);
constexpr int modes = 4;
constexpr const char *labels[] = {"baseline", "branch", "split", "R8"};

// Compare four pipelines with identical meshes and stamp after each full
// depth pass. The split path reuses a compacted patch list.
void sweep(const Gpu &gpu, const Terrain &field, const Relief &relief, const Pass &branch,
           const Pass &fine, const Pass &water, double density, double agl) {
    Image depth[modes];
    for (auto &d : depth) {
        d.create(gpu, extent, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    }
    std::array<double, runs> elapsed[modes]{};
    auto data = static_cast<Patch *>(relief.instances.ptr), separate = data + maxPatches;
    Frame frame;
    frame.create(gpu, 0);
    uint64_t patches = 0, subgrid = 0;
    for (int it = -warm; it < runs; ++it) {
        double t = double(it) * 2 * pi / runs;
        double x = -7048. + 304. * std::sin(t), y = -4788. + 304. * std::cos(t);
        Camera cam{{x, y, field.elevation(x, y) + agl},
                   orientation(t, -.85 + .22 * std::cos(t * 3.), .4 * std::sin(t))};
        cam.verticalFov = rad(62. + 19. * std::sin(2. * t));
        double clearance = relief.tiles.clearance2(field, cam.eye);
        double aspect = double(extent.width) / extent.height;
        int n = relief.tiles.select(field, cam, aspect, density, clearance, {data, maxPatches});
        int nf = 0;
        for (int i = 0; i < n; ++i) {
            if (data[i].step < 1.f) {
                separate[nf++] = data[i];
            }
        }
        int total = nf;
        for (int i = 0; i < n; ++i) {
            if (data[i].step >= 1.f) {
                separate[total++] = data[i];
            }
        }
        if (it >= 0) {
            patches += n;
            subgrid += nf;
        }
        Params params{cam.lens(aspect), relativeGrid(field, cam.eye), {float(clearance), 0}};
        auto cmd = frame.begin();
        auto draw = [&](const Pass &pass, int start, int count) {
            if (count) {
                pass.bind(cmd, 0, &params);
                vkCmdDrawIndexed(cmd, patchCells * patchCells * 6, count, 0, 0, start);
            }
        };
        for (int k = 0; k < modes; k++) {
            int mode = (it + k + warm) % modes;
            beginDrawing(cmd, nullptr, &depth[mode], true);
            vkCmdBindIndexBuffer(cmd, relief.indices.handle, 0, VK_INDEX_TYPE_UINT16);
            if (mode == 0) {
                draw(relief.pipeline, 0, n);
            }
            if (mode == 1) {
                draw(branch, 0, n);
            }
            if (mode == 2) {
                draw(fine, maxPatches, nf);
                draw(relief.pipeline, maxPatches + nf, n - nf);
            }
            if (mode == 3) {
                draw(water, 0, n);
            }
            vkCmdEndRendering(cmd);
            frame.mark(labels[mode]);
        }
        frame.submit();
        frame.wait();
        if (it >= 0) {
            for (int k = 0; k < modes; k++) {
                elapsed[(it + k) % modes][it] = frame.report.ms[k] * 1000.;
            }
        }
    }
    printf("1920x1080 density %.0f AGL %.0f m · %.1f patches, %.1f subgrid\n", density, agl,
           double(patches) / runs, double(subgrid) / runs);
    for (int k = 0; k < modes; k++) {
        auto &q = elapsed[k];
        std::sort(q.begin(), q.end());
        printf(" %8s GPU µs p50 %.3f p95 %.3f p99 %.3f\n", labels[k], q[runs / 2],
               q[runs * 95 / 100], q[runs * 99 / 100]);
    }
}
} // namespace

int main() try {
    fly::Terrain field;
    field.loadFjord();
    fly::Gpu gpu;
    gpu.open();
    if (!gpu.timerBits) {
        throw std::runtime_error("No GPU timestamps");
    }
    fly::Relief relief;
    relief.create(gpu, field);
    fly::Lakes lakes;
    lakes.find(field);
    fly::Image wet;
    wet.upload(gpu, relief.heights.extent, VK_FORMAT_R8_UNORM, lakes.water.data(),
               lakes.water.size());
    fly::Pass branch, fine, water;
    auto bindings = {fly::texture(relief.heights, gpu.linear),
                     fly::storage(relief.instances, stride)};
    branch.graphics(gpu, "erosion-branch.vert", nullptr, {}, bindings, sizeof(Params));
    fine.graphics(gpu, "erosion-fine.vert", nullptr, {}, bindings, sizeof(Params));
    water.graphics(gpu, "erosion-water.vert", nullptr, {},
                   {fly::texture(relief.heights, gpu.linear),
                    fly::storage(relief.instances, stride), fly::texture(wet, gpu.linear)},
                   sizeof(Params));
    for (auto [density, agl] :
         {std::pair{160., 90.}, std::pair{320., 90.}, std::pair{160., 2600.}}) {
        sweep(gpu, field, relief, branch, fine, water, density, agl);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
