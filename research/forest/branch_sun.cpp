#include "renderer.hpp"
#include "scene.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;

namespace {
using Depth = std::vector<uint16_t>;
constexpr int n = Forest::Stand::side;
constexpr double pixels = n / Forest::Stand::span;

// Resolve toroidal storage to the current logical light frame.
int index(const Forest::Stand &pass, int u, int v) {
    constexpr int stride = n / Forest::Stand::tiles;
    return (v + stride * pass.shiftY) % n * n + (u + stride * pass.shiftX) % n;
}

// Split by species/variant so coincident depths in the two sets must
// come from different trees. Preserve the game's vertex and mask paths.
Depth partition(const Gpu &gpu, Forest &forest, Buffer &read, int parity) {
    auto &pass = forest.stand;
    std::array<unsigned, Forest::models> counts{};
    for (auto &entry : pass.donors) {
        ++counts[entry.model];
    }
    // Build an independent, complete list after the final frame fence.
    auto dst = static_cast<Forest::Stand::Transform *>(pass.transforms.ptr);
    std::array<unsigned, Forest::models> next{};
    for (int i = 1; i < Forest::models; ++i) {
        next[i] = next[i - 1] + counts[i - 1];
    }
    for (auto &entry : pass.donors) {
        dst[next[entry.model]++] = entry.projection;
    }
    auto cmd = gpu.begin();
    beginDrawing(cmd, nullptr, &pass.depth, true);
    pass.cast.bind(cmd, 0);
    vkCmdBindIndexBuffer(cmd, forest.geometry.handle, forest.indexOffset, VK_INDEX_TYPE_UINT16);
    unsigned start = 0;
    for (int i = 0; i < Forest::models; ++i) {
        if (counts[i] && (i / branches::levels) % 2 == parity) {
            auto m = forest.modelsByType[i];
            vkCmdDrawIndexed(cmd, m.indexCount, counts[i], m.firstIndex, int(m.firstVertex), start);
        }
        start += counts[i];
    }
    vkCmdEndRendering(cmd);
    pass.depth.readback(cmd, read);
    gpu.finish(cmd);
    auto p = static_cast<uint16_t *>(read.ptr);
    return {p, p + n * n};
}
} // namespace

int main() try {
    Terrain field;
    const char *path = "assets/olden.efh";
    field.load({&path, 1}, 1);
    Gpu gpu;
    gpu.open();
    if (!gpu.timerBits) {
        throw std::runtime_error("Need timestamps to track projection refreshes");
    }
    Renderer renderer;
    renderer.create(gpu, field, {960, 540});
    auto &forest = renderer.forest;
    auto &pass = forest.stand;
    Frames queue;
    queue.create(gpu);
    Buffer read;
    read.create(gpu, n * n * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Scene scene;
    scene.temporal = false;
    scene.wind.speed = 0.;
    scene.light.sun = orientation(rad(238), rad(40)).forward;
    V3 axis = unit(pack(scene.light.sun).xyz()), x = unit(cross(zenith, axis)), y = cross(axis, x);
    for (auto p : {Point{5831., 3224.2, 314.5}, Point{3979.094, 1423.844, 4.2}}) {
        Point anchor{};
        Depth base(n * n);
        uint64_t covered = 0, changed = 0, overlap = 0, mismatches = 0;
        uint32_t updates = 0, trees = 0, triangles = 0, edge = 0;
        double total = 0., cold = 0.;
        // Translate in the plane normal to the sun, cross several cache
        // boundaries and change both attitude and field of view.
        for (int i = 0; i < 32; ++i) {
            double phase = i * (1.60 * pi / 31.);
            auto eye = p + x * (5.75 * std::sin(phase)) + y * (3.25 * (std::cos(phase) - 1.));
            scene.camera = {eye, orientation(phase, rad(-12.)), rad(i % 2 ? 31. : 53.)};
            auto &slot = queue.slots[i % framesInFlight];
            auto cmd = slot.begin();
            renderer.record(cmd, slot.index, field, scene, &slot);
            pass.depth.readback(cmd, read);
            slot.submit();
            slot.wait();
            const auto *now = static_cast<const uint16_t *>(read.ptr);
            for (unsigned j = 0; j < slot.report.count; ++j) {
                if (std::string_view(slot.report.names[j]) == "branch shadow") {
                    total += slot.report.ms[j];
                    ++updates;
                    if (i == 0) {
                        cold = slot.report.ms[j];
                    } else {
                        edge = std::max(edge, pass.triangles);
                    }
                    trees = std::max(trees, unsigned(pass.donors.size()));
                    triangles = std::max(triangles, pass.triangles);
                }
            }
            if (!i) {
                std::copy_n(now, n * n, base.data());
                anchor = pass.centre;
            }
            V3 move = anchor - pass.centre;
            int dx = int(std::round(dot(x, move) * pixels));
            int dy = int(std::round(dot(y, move) * pixels));
            if (std::abs(dx) >= n / 3 || std::abs(dy) >= n / 3 || std::abs(dot(axis, move)) > .001) {
                throw std::runtime_error("Light origin did not follow in-plane translation");
            }
            for (int v = n * 3 / 8; v < n * 5 / 8; ++v) {
                for (int u = n * 3 / 8; u < n * 5 / 8; ++u) {
                    int a = base[v * n + u];
                    int b = now[index(pass, u + dx, v + dy)];
                    covered += bool(a || b);
                    changed += std::abs(a - b) > 2;
                }
            }
        }
        Depth combined(static_cast<uint16_t *>(read.ptr), static_cast<uint16_t *>(read.ptr) + n * n);
        auto a = partition(gpu, forest, read, 0);
        auto b = partition(gpu, forest, read, 1);
        for (int i = 0; i < n * n; ++i) {
            int rolled = combined[index(pass, i % n, i / n)];
            mismatches += std::abs(rolled - std::max(a[i], b[i])) > 2;
            overlap += a[i] && b[i] && std::abs(int(a[i]) - b[i]) > 200;
        }
        if (!updates) {
            throw std::runtime_error("Missing projection timestamps");
        }
        printf("Eye %.1f %.1f | full %.3f ms | %u of 31 edge refreshes %.3f ms mean | "
               "max %u trees %u triangles, edge %u | %llu occupied %llu changed | "
               "%llu separated cross-tree pairs, %llu partition errors\n",
               p.x, p.y, cold, updates - 1, (total - cold) / std::max(1u, updates - 1),
               trees, triangles, edge, (unsigned long long)covered, (unsigned long long)changed,
               (unsigned long long)overlap, (unsigned long long)mismatches);
        if (updates < 3 || updates > 18 || covered < 20000 || changed * 200 > covered ||
            overlap < 5000 || mismatches > n * n / 1000 || edge >= triangles) {
            throw std::runtime_error("Unstable or empty stand projection");
        }
        pass.valid = false;
    }
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
