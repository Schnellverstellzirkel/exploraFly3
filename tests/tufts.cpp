#include "erosion.hpp"
#include "renderer.hpp"
#include "tufts.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
void require(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

struct Root {
    F4 base;
    uint32_t payload[4];
};

struct Header {
    VkDrawIndexedIndirectCommand leaves;
    uint32_t pad[3];
};

static_assert(sizeof(Root) == 32 && sizeof(Header) == 32);

constexpr VkExtent2D size{1920, 1080};
constexpr Point meadow{5380., 4040., 4.625};

void selectTests(const Terrain &field) {
    Camera view{meadow + V3{0., 0., 10.}, orientation(rad(35), rad(-29)), rad(52.)};
    auto low = tufts::select(field, view, size);
    require(low.side > 0, "Low pasture rejected");
    require(low.side <= 50 && low.params.screen.x <= 60., "Oversized pasture grid");
    view.eye.z += 200.;
    require(!tufts::select(field, view, size).side, "High flight generated grass");
    view.eye = {20460., 20460., 3.};
    require(!tufts::select(field, view, size).side, "Sea generated grass");
    view.eye = {-1.e12, -1.e12, 14.};
    require(!tufts::select(field, view, size).side, "Outer horizon generated grass");

    constexpr int n = 100000;
    uint64_t count = 0;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i) {
        view.eye = meadow + V3{(i % 501) * .02, (i % 997) * .01, i % 2 ? 10. : 300.};
        count += tufts::select(field, view, size).side;
    }
    auto elapsed =
        std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
    require(count == uint64_t(n / 2) * low.side, "Unexpected active count");
    std::printf("Tuft selection %.0f ns/call · %d tests\n", elapsed / n, n);
}

void copyRecords(VkCommandBuffer cmd, const Tufts &grass, uint32_t frame, const Buffer &read) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
    VkBufferCopy region{frame * tufts::stride, 0, tufts::stride};
    vkCmdCopyBuffer(cmd, grass.stream.handle, read.handle, 1, &region);
}

void validate(const Terrain &field, const Lakes &lakes, const Scene &state, const Buffer &read) {
    auto header = static_cast<const Header *>(read.ptr);
    auto count = header->leaves.instanceCount;
    require(count > 0 && count < tufts::capacity, "No visible blades or budget exhausted");
    std::vector<double> errors(count);
    auto roots = reinterpret_cast<const Root *>(header + 1);
    auto eye = state.camera.eye;
    for (uint32_t i = 0; i < count; ++i) {
        auto p = roots[i].base;
        require(p.w >= .025f && p.w < .35f, "Implausible leaf extent");
        auto ground = erosion::ground(field, eye.x + p.x, eye.y + p.y, lakes.water, .25);
        constexpr double earth = 6371000.;
        double r2 = double(p.x) * p.x + double(p.y) * p.y;
        double drop = r2 / (earth + std::sqrt(earth * earth - r2));
        errors[i] = std::abs(eye.z + double(p.z) + drop - ground.height);
        require(std::isfinite(errors[i]), "Invalid grass contact");
    }
    std::sort(errors.begin(), errors.end());
    std::printf("%5.1f m AGL · %6u tillers · contact p95 %.4f, max %.4f mm\n",
                eye.z - field.ground(eye), count, 1.e3 * errors[(count * 95) / 100],
                1.e3 * errors.back());
    require(errors.back() < .002, "Disconnected grass");
}

} // namespace

int main() try {
    Terrain field;
    const char *path = "assets/olden.efh";
    field.load({&path, 1}, 1);
    selectTests(field);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Lakes lakes;
    lakes.find(field);
    Buffer read;
    read.create(gpu, tufts::stride, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Scene state;
    state.weather.cover = 0.;
    state.density = 168;
    state.light.sun = orientation(rad(238), rad(40)).forward;
    uint32_t frame = 0;
    for (double h : {10., 1.6, .3, 32., 10., 10.}) {
        double pitch = h == 10. ? -29. : h > 20. ? -63. : -23.;
        double n = state.time;
        state.camera = {meadow + V3{n * .5, n * .8, h},
                        orientation(rad(35. + 14. * n), rad(pitch), rad(n)), rad(52.)};
        auto cmd = gpu.begin();
        renderer.record(cmd, frame, field, state);
        require(renderer.tufts.work[frame].side > 0, "Active grass rejected");
        copyRecords(cmd, renderer.tufts, frame, read);
        gpu.finish(cmd);
        validate(field, lakes, state, read);
        state.time += .7;
        frame = (frame + 1) % framesInFlight;
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
