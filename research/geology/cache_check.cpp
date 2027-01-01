// Time the cache in isolation. Keep the comparison dispatch and host
// readback out of the measured interval, including on the first frame.
#include "buffer_dependency.hpp"
#include "frames.hpp"
#include "strata_cache.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;
namespace {
constexpr int n = 65536;
struct Probe {
    uint32_t cached, direct;
    int x, y;
};
struct Anchor {
    int x, y;
};

void run(const Gpu &gpu, const Terrain &field) {
    Image heights;
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * sizeof(uint16_t));
    Buffer source, readback;
    auto data = field.grades.payload();
    source.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), data.size_bytes());
    readback.create(gpu, sizeof(Probe) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    StrataCache cache;
    cache.create(gpu, heights, source, true);
    VkMemoryRequirements mem{};
    vkGetImageMemoryRequirements(gpu.device, cache.field.handle, &mem);
    std::printf("Cache %u square, %llu bytes\n", cache.field.extent.width,
                (unsigned long long)mem.size);
    Pass check;
    check.compute(
        gpu, "strata_check.comp",
        {texture(heights, gpu.linear), storage(source), output(cache.field), storage(readback)},
        sizeof(GridFrame));
    Frame frame;
    frame.create(gpu, 0);
    int covered = 0, probed = 0;
    Anchor last{-99999, -99999};
    const int cells = cache.field.extent.width / 4;
    auto grid = [&](Anchor a) {
        return relativeGrid(field, field.origin + V3{gridStep * a.x, gridStep * a.y, 300.});
    };
    auto verify = [&](Anchor a) {
        auto cmd = frame.begin();
        auto g = grid(a);
        bool ran = cache.update(cmd, g);
        if (ran != (a.x != last.x || a.y != last.y) || cache.update(cmd, g)) {
            throw std::runtime_error("Incorrect refresh");
        }
        frame.mark("decode");
        check.bind(cmd, 0, &g);
        vkCmdDispatch(cmd, n / 64, 1, 1);
        bufferDependency(cmd, readback, 0, readback.size, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                         VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                         VK_ACCESS_2_HOST_READ_BIT);
        frame.submit();
        frame.wait();
        if (!probed) {
            std::printf("Cold %.4f ms\n", frame.report.ms[0]);
        }
        auto p = static_cast<const Probe *>(readback.ptr);
        for (int i = 0; i < n; ++i) {
            if (p[i].cached != p[i].direct) {
                std::fprintf(stderr, "Shift %d %d at %d %d: %08x vs %08x\n", a.x - last.x,
                             a.y - last.y, p[i].x, p[i].y, p[i].cached, p[i].direct);
                throw std::runtime_error("Stale terrain control");
            }
            covered += bool(p[i].direct & 15u);
            ++probed;
        }
        last = a;
    };
    Anchor a{2484, 546};
    verify(a);
    verify(a);
    const Anchor steps[] = {{1, 0},          {-1, 0},    {0, 1},         {0, -1},
                            {1, 1},          {-1, 1},    {-1, -1},       {1, -1},
                            {2, 3},          {17, -29},  {-89, -111},    {-cells + 1, 1},
                            {cells + 2, -1}, {0, cells}, {1, -cells + 5}};
    for (auto d : steps) {
        a = {a.x + d.x, a.y + d.y};
        verify(a);
    }
    for (int u : {1, 2048, 4095, 4096, 4097, 6144, 8191, 8210, 10}) {
        verify({u, 1500});
    }
    if (!covered) {
        throw std::runtime_error("Empty survey");
    }
    std::printf("%d exact comparisons, %d supported\n", probed, covered);

    constexpr Anchor shifts[] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {3, -3}, {17, 29}, {gridSide, 0}};
    for (auto d : shifts) {
        std::vector<double> time;
        bool jump = d.x == gridSide;
        int batch = jump ? 1 : 8;
        int repeats = jump ? 9 : 60;
        for (int i = -2; i < repeats; ++i) {
            auto cmd = frame.begin();
            for (int j = 0; j < batch; ++j) {
                int alt = (i * batch + j) & 1;
                cache.update(cmd, grid({2484 + alt * d.x, 546 + alt * d.y}));
            }
            frame.mark("update");
            frame.submit();
            frame.wait();
            if (i >= 0) {
                time.push_back(1.e3 * frame.report.ms[0] / batch);
            }
        }
        std::sort(time.begin(), time.end());
        std::printf("step %4d %4d  p50/p95 us  %8.3f %8.3f\n", d.x, d.y, time[time.size() / 2],
                    time[time.size() * 95 / 100]);
    }
}
} // namespace
int main() try {
    Terrain field;
    const char *names[] = {"assets/fjord.efh", "assets/olden.efh"};
    field.load(names, 2);
    Gpu gpu;
    gpu.open();
    run(gpu, field);
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
