#include "pass.hpp"
#include "terrain.hpp"
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;
constexpr uint32_t general = 131072;
constexpr uint32_t count = general + 8192;

struct Case {
    F4 probe, block;
};

Case generate(GridFrame frame, unsigned i, uint32_t &seed) {
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216.f);
    };
    float fine = .25f / float(1u << (i % 3));
    float density = 96.f + 224.f * random();
    double theta = 2 * pi * random();
    float phase = .66f + .44f * random();
    if (i % 9 == 0) {
        phase = .998f + .003f * random();
    }
    double radius = fine * (1 << int(5 * random())) * density * gridStep * phase;
    float x = float(radius * std::cos(theta)), y = float(radius * std::sin(theta));
    float clearance = float(radius * random() * 1.18);
    float d2 = clearance * clearance;
    if (i >= general) {
        // Put both coordinates on the same bin centre in a dyadic block.
        // These exact diagonals exercise both sides of the fold in
        // patchFacetAt, including skinny faces close to a collapse.
        double pitch = 32 * fine * gridStep;
        double offset = (std::floor(random() * 16 * pitch) + .5) / 16;
        auto diagonal = [&](double axis, double eye, double anchor) {
            double origin = anchor * gridStep + eye;
            return float(std::floor((axis + origin) / pitch) * pitch + offset - origin);
        };
        x = diagonal(x, frame.eye.x, frame.anchor.x);
        y = diagonal(y, frame.eye.y, frame.anchor.y);
    } else if ((i & 31u) == 1) {
        // Explicit points lying on nominal block edges and corners.
        double pitch = 2 * fine * gridStep;
        x = float(std::round((x + frame.eye.x) / pitch) * pitch - frame.eye.x);
        if (i & 32u) {
            y = float(std::round((y + frame.eye.y) / pitch) * pitch - frame.eye.y);
        }
    }
    auto block = [&](double axis, double eye, double anchor, double step) {
        return std::floor((anchor + (axis + eye) / gridStep) / step) * step;
    };
    // Top-down traversal independent of patchFacetAt's logarithm and
    // nearest-parent correction. Start at the actual 4096-cell root.
    double s = 256.;
    while (s > fine) {
        double span = s * 16;
        auto gap2 = [&](double axis, double eye, double anchor) {
            double lo = (block(axis, eye, anchor, span) - anchor) * gridStep - eye;
            double gap = std::max({lo, -lo - span * gridStep, 0.});
            return gap * gap;
        };
        double g2 = gap2(x, frame.eye.x, frame.anchor.x) + gap2(y, frame.eye.y, frame.anchor.y);
        double cutoff = .5 * s * gridStep * density;
        if (std::max(double(d2), g2) >= cutoff * cutoff) {
            break;
        }
        s *= .5;
    }
    return {{x, y, density, d2},
            {float(block(x, frame.eye.x, frame.anchor.x, 2 * s)),
             float(block(y, frame.eye.y, frame.anchor.y, 2 * s)), float(s), fine}};
}

void test(const Gpu &gpu, GridFrame frame) {
    uint32_t seed = 2351657;
    std::vector<Case> probes(count);
    for (unsigned i = 0; i < count; i++) {
        probes[i] = generate(frame, i, seed);
    }
    Buffer points, result;
    points.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(), sizeof(Case) * count);
    result.create(gpu, sizeof(F4) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "erosion_facetcheck.comp", {storage(points), storage(result)}, sizeof(frame));
    auto cmd = gpu.begin();
    pass.bind(cmd, 0, &frame);
    vkCmdDispatch(cmd, count / 64, 1, 1);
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
    auto out = static_cast<const F4 *>(result.ptr);
    int level = 0, collapsed = 0, outside = 0, missed = 0, internal = 0, shown = 0;
    float gap = 0, err = 0;
    for (unsigned i = 0; i < count; i++) {
        auto [p, b] = probes[i];
        auto r = out[i];
        bool edge = !(r.x <= .0002f), bad = !(r.y > 0), wrong = !(r.z <= .0002f),
             coarse = r.w != b.z;
        if ((bad || edge || wrong || coarse) && shown < 6) {
            printf("%u x %.9g y %.9g density %.9g clearance² %.9g, blk %.7g %.7g step %.7g min "
                   "%.6g, edge %.9g area %.9g gap %.9g active %.6g\n",
                   i, p.x, p.y, p.z, p.w, b.x, b.y, b.z, b.w, r.x, r.y, r.z, r.w);
            shown++;
        }
        level += coarse;
        collapsed += bad;
        outside += edge;
        missed += wrong;
        internal += wrong && r.x < -.0002f;
        gap = std::max(gap, r.x);
        err = std::max(err, r.z);
    }
    printf("anchor %.0f %.0f · %u probes, level %d collapsed %d outside %d max %.8g, mismatch %d "
           "interior %d max %.8g\n",
           frame.anchor.x, frame.anchor.y, count, level, collapsed, outside, gap, missed, internal,
           err);
    if (level || collapsed || outside || missed) {
        throw std::runtime_error("Morphed facet lookup mismatch");
    }
}
} // namespace

int main() try {
    fly::Gpu gpu;
    gpu.open();
    for (auto anchor :
         {fly::F4{1541, 1673}, fly::F4{11431, 1483}, fly::F4{1271, 14966}, fly::F4{9522, 10386}}) {
        test(gpu, {anchor, {2.875f, -4.75f, 1312, 10}});
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
