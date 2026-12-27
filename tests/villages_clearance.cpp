#include "villages_clearance.hpp"
#include "plots_enclosures.hpp"
#include "pass.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
using namespace fly;
using namespace fly::village;

struct Site {
    double x, y, c, s, w, h;
    int flag, id;
};

struct Point2D {
    float x, y, region, unused;
};

struct Expected {
    double any = 8, landing = 8;
};

// Deliberately test all boxes independently of their directory and coding.
Expected measure(const std::vector<Site> &sites, Point2D p) {
    Expected r;
    for (auto q : sites) {
        if (p.region != q.id) {
            continue;
        }
        double dx = p.x - q.x, dy = p.y - q.y;
        double a = std::abs(dx * q.c + dy * q.s) - q.w;
        double b = std::abs(dy * q.c - dx * q.s) - q.h;
        double d = (a > 0 && b > 0) ? std::hypot(a, b) : std::max(a, b);
        if (q.flag == 4) {
            d = std::hypot(std::max(a, 0.), dy * q.c - dx * q.s) - q.h;
        }
        r.any = std::min(r.any, d);
        if (q.flag == 1) {
            r.landing = std::min(r.landing, d);
        }
    }
    return r;
}

std::vector<Enclosure> initial() {
    std::ifstream in("assets/olden.efb", std::ios::binary);
    Header header;
    if (!in.read(reinterpret_cast<char *>(&header), sizeof(Header)) || header.count != 120) {
        throw std::runtime_error("Olden asset missing");
    }
    std::vector<Enclosure> boxes;
    for (uint32_t i = 0; i < header.count; i++) {
        Roof r;
        if (!in.read(reinterpret_cast<char *>(&r), sizeof(Roof)) || !r.valid()) {
            throw std::runtime_error("Olden asset invalid");
        }
        enclose(boxes, r, 1);
    }
    auto storage = plots::enclosures();
    for (auto q : storage) {
        if (q.region == 1) {
            boxes.push_back(q);
        }
    }
    auto table = makeClearance(boxes);
    printf("%zu Olden boxes, %zu bytes\n", boxes.size(), table.size() * 4);
    if (boxes.size() < 184 || table.size() > 5000) {
        throw std::runtime_error("Unexpected Olden dimensions");
    }
    if (clearance(makeClearance({}), 1, 22400, 23800) != 8) {
        throw std::runtime_error("Nonempty survey");
    }
    // Include a box across a page corner, a large diagonal and both island edges.
    boxes.push_back({0., 0., .5, 4., 6., 2, 0});
    boxes.push_back({20476., 20470., .785398, 120., 120., 1, 2});
    boxes.push_back({-2., 125., .64, 86., 3.1, 4, 0});
    boxes.push_back({-8., 126., 1.57, .33, 7.25, 4, 0});
    boxes.push_back({-20477., -20477., 1., .55, 4., 0, 5});
    return boxes;
}
} // namespace

int main() try {
    auto boxes = initial();
    // Two directory spans share one page. Fields have no hard clearance.
    const std::array<Meadow, 2> fields{
        {{0., 0., .26, 108., 66., 0xd1737a81u, 0}, {20412., 20392., .4, 88., 31., 0x7798c72fu, 2}}};
    auto table = makeClearance(boxes, fields);
    std::vector<Site> sites;
    for (auto b : boxes) {
        sites.push_back({b.x + 20480, b.y + 20480, std::cos(b.angle), std::sin(b.angle),
                         b.length / 2, b.width / 2, b.flag, b.region});
    }
    constexpr unsigned n = 65536;
    std::vector<Point2D> probes(n);
    uint32_t seq = 33;
    auto random = [&]() {
        seq = seq * 1664525u + 1013904223u;
        return (double(seq >> 8u) * (1. / 8388608.)) - 1.;
    };
    for (unsigned k = 0; k < n; k++) {
        auto q = sites[k % sites.size()];
        double dx = (q.w + 15) * random(), dy = (q.h + 15) * random();
        auto &p = probes[k];
        p = {float(q.x + q.c * dx - q.s * dy), float(q.y + q.s * dx + q.c * dy), float(q.id), 0.f};
        if (!(k % 11)) {
            p.x = std::round(p.x / 32) * 32;
        }
        if (!(k % 13)) {
            p.y = std::round(p.y / 32) * 32;
        }
        if (!(k % 37)) {
            p.region = 255;
        }
        if (!(k % 41)) {
            p.region = -1;
        }
    }
    Gpu gpu;
    gpu.open();
    Buffer cover, src, dst;
    cover.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, table.data(), 4 * table.size());
    src.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(), sizeof(Point2D) * n);
    dst.create(gpu, sizeof(float) * 2 * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "villages_clearance_check.comp",
                 {storage(src), storage(dst), storage(cover)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, n / 64, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    auto result = static_cast<const float *>(dst.ptr);
    unsigned inside = 0;
    double fit = 0, parity = 0, square = 0;
    for (unsigned i = 0; i < n; ++i) {
        auto p = probes[i];
        auto truth = measure(sites, p);
        bool in = p.x >= 0 && p.x < 40960 && p.y >= 0 && p.y < 40960;
        if (!in) {
            truth = {};
        }
        auto packed = clearance(table, int(p.region), p.x, p.y);
        double value = result[i * 2], entry = result[i * 2 + 1];
        if (!(std::isfinite(value) && std::isfinite(entry))) {
            throw std::runtime_error("Invalid margins");
        }
        double error = std::max(std::abs(value - truth.any), std::abs(entry - truth.landing));
        fit = std::max(fit, error);
        square += error * error;
        parity = std::max(parity, std::abs(value - packed));
        inside += truth.any < 0.;
    }
    printf("%u queries, %u interior, max GPU-CPU %.7f m, max vs double %.6f m, RMS %.6f m\n", n,
           inside, parity, fit, std::sqrt(square / n));
    if (parity > .00004 || fit > .0065 || inside < 1000) {
        throw std::runtime_error("Footprint disagreement");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
