#include "renderer.hpp"
#include "erosion.hpp"
#include "lanes.hpp"
#include "villages_clearance.hpp"
#include "buffer_dependency.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <tuple>
#include <vector>

using namespace fly;

namespace {
using Key = std::tuple<int, int, int>;

struct Shoot {
    F4 p;
    uint32_t data[4];
};

struct Sample {
    double x, y, z;
    uint32_t bearing, variant;
};

using Plants = std::map<Key, Sample>;

struct Atlas {
    std::array<Understorey::Record, undergrowth::kinds> batch;
    Shoot shoots[4 * Understorey::sites];
};

static_assert(sizeof(Atlas) <= Understorey::stride);

void require(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}
} // namespace

int main() try {
    Terrain field;
    const char *data = "assets/olden.efh";
    field.load({&data, 1}, 1);
    auto roads = lanes::read("assets/lanes.efl");
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, {800, 480});
    const auto &land = renderer.forest.woodland->landUse();
    Lakes lakes;
    lakes.find(field);
    auto &pass = renderer.understorey;
    Buffer read;
    read.create(gpu, Understorey::stride, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Scene scene;
    scene.density = 168;
    scene.light.sun = orientation(rad(238), rad(40)).forward;
    std::array<uint32_t, undergrowth::kinds> peak{}, seen{};
    std::vector<double> errors;
    uint64_t matches = 0, visible = 0;
    double maxShift = 0., gap = 100.;
    unsigned step = 0;
    auto visit = [&](Point focus, double yaw, double pitch, double range, double fov,
                     Plants &prior) {
        uint32_t frame = step++ % framesInFlight;
        auto axes = orientation(rad(yaw), rad(pitch));
        scene.camera = {focus - axes.forward * range, axes, rad(fov)};
        scene.time += .037;
        auto eye = scene.camera.eye;
        auto cmd = gpu.begin();
        renderer.record(cmd, frame, field, scene);
        VkBufferCopy region{frame * Understorey::stride, 0, Understorey::stride};
        bufferDependency(cmd, pass.stream, region.srcOffset, region.size,
                         updateStages | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                         VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        vkCmdCopyBuffer(cmd, pass.stream.handle, read.handle, 1, &region);
        gpu.finish(cmd);
        auto &out = *static_cast<const Atlas *>(read.ptr);
        Plants next;
        for (int k = 0; k < undergrowth::kinds; ++k) {
            auto &c = out.batch[k];
            auto count = c.all.instanceCount;
            visible += c.draw.instanceCount;
            require(count == c.footprint.instanceCount && c.draw.instanceCount + c.hidden == count,
                    "Caster stream disagrees with visible and hidden plant counts");
            auto &header = pass.commands[k];
            require(c.start == header.start && c.end == header.end && c.step == header.step &&
                        c.radius == header.radius && count <= Understorey::sites * (k == 0 ? 2 : 1),
                    "Corrupt plant stream");
            peak[k] = std::max(peak[k], count);
            seen[k] += count;
            for (unsigned i = 0; i < count; ++i) {
                unsigned record =
                    i < c.draw.instanceCount ? c.start + i : c.end - 1 - (i - c.draw.instanceCount);
                auto &plant = out.shoots[record];
                auto p = plant.p;
                require(p.w >= .025 && p.w < 2.8 && plant.data[3] < undergrowth::variants,
                        "Unbounded specimen");
                double x = eye.x + p.x, y = eye.y + p.y;
                auto ground = erosion::ground(field, x, y, lakes.water, .25);
                double z = eye.z + p.z + (double(p.x) * p.x + double(p.y) * p.y) / (2. * 6371000.);
                double error = std::abs(z - ground.height);
                require(std::isfinite(error), "Invalid elevation");
                errors.push_back(error);
                V3 at = Point{x, y, z} - field.origin;
                double road = lanes::clearance(roads, 1, at.x, at.y);
                double built = village::clearance(land.clearance, 1, at.x, at.y);
                gap = std::min(gap, std::min(road, built) - c.radius * p.w);
                // One site per subcell. Use this discrete key to compare all
                // plants visible in consecutive frames independent of order.
                Key id{int(std::floor(at.x * 3.2)), int(std::floor(at.y * 3.2)), k};
                Sample now{x, y, z, plant.data[0], plant.data[3]};
                require(next.emplace(id, now).second, "Duplicate plant site");
                if (auto prev = prior.find(id); prev != prior.end()) {
                    auto &p0 = prev->second;
                    maxShift = std::max(maxShift, length(V3{x - p0.x, y - p0.y, z - p0.z}));
                    require(now.variant == p0.variant && now.bearing == p0.bearing,
                            "Owner changed with camera");
                    ++matches;
                }
            }
        }
        prior = std::move(next);
    };
    for (int site = 0; site < 2; site++) {
        Plants prior;
        Point anchor = site ? Point{5397.719, 2890.031, 179.1} : Point{3979.094, 1423.844, 3.54};
        for (int j = 0; j <= 54; j++) {
            double u = double(j) / 54.;
            visit(anchor, (site ? 150. : 262.) + u * 100., site ? -31. : -14., 1.7 + u * 10.,
                  55. - 34. * std::sin(u * pi), prior);
        }
    }
    for (int i = 0; i < undergrowth::kinds; ++i) {
        std::printf("form %i max %u/%u samples %u\n", i, peak[i], Understorey::sites * (i ? 1 : 2),
                    seen[i]);
        require(seen[i] > 30, "No examples in orbit");
    }
    std::printf("%llu camera plants\n", (unsigned long long)visible);
    std::sort(errors.begin(), errors.end());
    std::printf("%u frames, %zu root samples, p95 %.3f mm max %.3f mm, min clearance %.3f m, %llu "
                "repeat sites max shift %.4f mm\n",
                step, errors.size(), 1.e3 * errors[errors.size() * 95 / 100], 1.e3 * errors.back(),
                gap, (unsigned long long)matches, 1.e3 * maxShift);
    require(matches >= 1500 && maxShift < .00005, "Plants slipped on the slope");
    require(gap > .035, "Plant reached into a road or building");
    require(errors.back() < .002, "Disconnected plant");
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
