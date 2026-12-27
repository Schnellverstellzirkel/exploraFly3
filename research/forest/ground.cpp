#include "forest_floor.hpp"
#include "../optics/probe.hpp"
#include <cstdio>
#include <cstring>
#include <stdexcept>
using namespace fly;

int main() try {
    const char *maps[] = {"assets/olden.efh"};
    Terrain field;
    field.load(maps, 1);
    Survey cover;
    cover.read(field);
    warmCrowns();
    auto pages = std::make_unique<ForestPages>(field, std::move(cover));
    auto staging = std::make_unique_for_overwrite<PackedCrown[]>(ForestPages::capacity);
    Gpu gpu;
    gpu.open();
    ForestFloor bed;
    bed.create(gpu);
    research::Radiance probe;
    probe.create(gpu, bed.influence);
    constexpr int n = ForestFloor::extent, scale = n / (2 * ForestFloor::halfMetres);
    std::vector<F4> previous(n * n);
    unsigned frame = 0, moved = 0, peak = 0;
    uint64_t checked = 0, different = 0, active = 0;
    double maxError = 0.;
    auto visit = [&](Point eye, bool compare) {
        frame ^= 1;
        pages->update(frame, eye, staging.get());
        auto cmd = gpu.begin();
        bed.influence.transition(cmd, sampled);
        int lastX = bed.x, lastY = bed.y;
        auto at = bed.update(cmd, frame, *pages, eye);
        if (!at.w) {
            throw std::runtime_error("No ground around test site");
        }
        probe.read(cmd);
        gpu.finish(cmd);
        peak = std::max(peak, bed.size);
        auto now = static_cast<const F4 *>(probe.raw.ptr);
        if (compare) {
            int dx = (bed.x - lastX) * scale, dy = (bed.y - lastY) * scale;
            moved += dx || dy;
            for (int y = std::max(0, -dy); y < std::min(n, n - dy); ++y) {
                for (int x = std::max(0, -dx); x < std::min(n, n - dx); ++x) {
                    const auto &a = previous[(y + dy) * n + x + dx], &b = now[y * n + x];
                    auto d = std::max({std::abs(a.x - b.x), std::abs(a.y - b.y),
                                       std::abs(a.z - b.z), std::abs(a.w - b.w)});
                    maxError = std::max(maxError, double(d));
                    ++checked;
                    different += d > 0.;
                    active += b.z + b.w > 0.;
                }
            }
        }
        std::memcpy(previous.data(), now, previous.size() * sizeof(F4));
    };
    for (Point p : {Point{3979., 1424., 4.}, Point{5398., 2891., 181.}}) {
        visit(p, false);
        for (V3 step : {V3{.1, 0., 0.}, V3{8, 0, 0}, V3{16, 8, 0}, V3{8, 16, 0}, V3{0, 8, 0},
                        V3{-8, 0, 0}, V3{0, 0, 0}}) {
            visit(p + step, true);
        }
        auto cmd = gpu.begin();
        if (bed.update(cmd, frame, *pages, p + V3{0, 0, 3200}).w != 0) {
            throw std::runtime_error("Active at altitude");
        }
        gpu.finish(cmd);
    }
    printf("Swept %u grid steps, %u peak sites, %llu shared samples, %llu active, %llu changed, "
           "peak delta %.3f codes\n",
           moved, peak, (unsigned long long)checked, (unsigned long long)active,
           (unsigned long long)different, maxError * 255.);
    return moved == 12 && active > checked / 10 && maxError < 1.01 / 255. &&
                   different < checked / 1000
               ? 0
               : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
