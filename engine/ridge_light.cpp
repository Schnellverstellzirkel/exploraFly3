#include "ridge_light.hpp"
#include <cstdlib>

namespace fly {
namespace {
struct Push {
    Lens lens;
    GridFrame grid;
    F4 limits, detail;
};
static_assert(sizeof(Push) == 128);

struct Casters {
    const Axes &basis;
    double radius;
    const Terrain &field;
    const joint::Exposure &exposure;
    Patch *packet;
    int count{}, cut{};
    bool changed{};

    // Test the full sheared slab along the shaft, including blockers
    // outside the lens. Range includes lateral slip and residual height.
    bool intersects(V3 p, double half, double dz) const {
        auto crosses = [&](V3 n, double extent) {
            return std::abs(dot(n, p)) <= extent + (std::abs(n.x) + std::abs(n.y)) * (half + 12.) +
                                              std::abs(n.z) * (dz + 16.);
        };
        return crosses(basis.forward, 2. * radius) && crosses(basis.right, radius) &&
               crosses(basis.up, radius);
    }
    void visit(const PatchTree &tree, V3 centre, int level, int i, int j) {
        if (count >= RidgeLight::packetCapacity) {
            return;
        }
        auto range = tree.at(level, i, j);
        double lo = altitude(range.lo), hi = altitude(range.hi);
        if (hi <= 0.) {
            return;
        }
        double span = smallestSpan * (1 << level);
        V3 c{(i + .5) * span, (j + .5) * span, .5 * (hi + lo)};
        if (!intersects(c - centre, .5 * span, .5 * (hi - lo))) {
            return;
        }
        if (level > 0) {
            for (int q = 0; q < 4; ++q) {
                visit(tree, centre, level - 1, 2 * i + (q & 1), 2 * j + (q >> 1));
            }
            return;
        }
        int x = tree.x + i * patchSide, y = tree.y + j * patchSide;
        bool movable = bool(exposure.at(x, y));
        changed |= movable || field.grades.at(x * 4 + 8, y * 4 + 8) != 0;
        packet[count++] = {float(x), float(y), .25f, 0.f};
        if (movable) {
            std::swap(packet[cut++], packet[count - 1]);
        }
    }
};

// Aim the local cache at the first survey crossing. This affects only
// cache residency and never decides whether a point is in sunlight.
double sight(const Terrain &field, const Camera &camera, double limit) {
    double gap = 1.e6;
    for (double d = 0.; d <= limit; d += gridStep) {
        Point p = camera.eye + camera.axes.forward * d;
        double dh = p.z - field.elevation(p.x, p.y);
        if (dh <= 0.) {
            return d ? d - gridStep * (-dh) / (gap - dh) : 0.;
        }
        gap = dh;
    }
    return 0.;
}

void beginPage(VkCommandBuffer cmd, Image &target, int idx, bool clear) {
    beginDrawing(cmd, nullptr, &target, clear);
    VkRect2D rect{{idx * RidgeLight::side, 0}, {RidgeLight::side, RidgeLight::side}};
    if (!clear) {
        VkClearAttachment erase{VK_IMAGE_ASPECT_DEPTH_BIT};
        VkClearRect page{rect, 0, 1};
        vkCmdClearAttachments(cmd, 1, &erase, 1, &page);
    }
    VkViewport vp{float(rect.offset.x),      0, float(rect.extent.width),
                  float(rect.extent.height), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &rect);
}
} // namespace

void RidgeLight::create(const Gpu &gpu, const Outcrops &outcrop, Binding heights, Binding patches,
                        Binding lake, Binding grades) {
    if (!outcrop.exposure) {
        return;
    }
    if (const char *v = std::getenv("EF3_RIDGE_LIGHT"); v && !std::atoi(v)) {
        return;
    }
    depth.create(gpu, {side * count, side}, VK_FORMAT_D16_UNORM,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    constexpr Raster raster{VK_FORMAT_UNDEFINED, VK_FORMAT_D16_UNORM, VK_CULL_MODE_NONE};
    host.graphics(gpu, "ridge_base.vert", nullptr, raster,
                  {heights, patches, lake, grades, texture(outcrop.charts, gpu.repeat),
                   storage(outcrop.pages)},
                  sizeof(Push));
    detail.graphics(gpu, "ridge_strips.vert", nullptr, raster,
                    {storage(outcrop.stream), texture(outcrop.charts, gpu.repeat)}, sizeof(Push));
}

bool RidgeLight::update(VkCommandBuffer cmd, uint32_t frame, const Terrain &field,
                        const Tiles &tiles, const Camera &camera, double density, V3 light,
                        Outcrops &outcrop, Buffer &instances, const Buffer &indices,
                        RidgeFrame &projection) {
    if (!depth.view) {
        return false;
    }
    bool refreshed = false;
    V3 sun = unit(light);
    if (norm2(direction - sun) > 1.e-12) {
        for (auto &page : pages) {
            page.valid = false;
        }
        direction = sun;
    }
    V3 right = unit(cross(zenith, sun), east);
    Axes basis{right, sun, cross(sun, right)};
    projection.right = pack(basis.right);
    projection.up = pack(basis.up);
    double target = sight(field, camera, density * 1.78);
    for (int k = 0; k < count; ++k) {
        if (sun.z <= 0.) {
            break;
        }
        double radius = k ? 320. : 80.;
        auto &page = pages[k];
        double d = target > .6 * radius ? target : .5 * target;
        Point aim = camera.eye + camera.axes.forward * d;
        V3 gap = basis.local(aim - page.centre);
        if (!page.valid || std::max(std::abs(gap.x), std::abs(gap.z)) > .32 * radius ||
            std::abs(gap.y) > .75 * radius) {
            auto snap = [](double v, double step) { return std::round(v / step) * step; };
            V3 q = basis.local(aim - field.origin);
            page.centre = field.origin + basis.world({snap(q.x, .5 * radius), snap(q.y, radius),
                                                      snap(q.z, .5 * radius)});
            uint32_t base = 3 * maxPatches + k * packetCapacity;
            auto packet = static_cast<Patch *>(instances.ptr) + frame * storageCount + base;
            Casters list{basis, radius, field, *outcrop.exposure, packet};
            for (auto &tree : tiles.trees) {
                auto p = field.origin + V3{tree.x * gridStep, tree.y * gridStep, 0.};
                list.visit(tree, page.centre - p, rootLevel, 0, 0);
            }
            page.valid = true;
            Lens lens{pack(basis.right, radius), pack(sun, 2. * radius), pack(basis.up, radius)};
            Push push{lens,
                      relativeGrid(field, page.centre),
                      {2.f, 0.f, -1.f, float(base)},
                      pack(outcrop.exposure->gain)};
            // A full packet is ambiguous. Drop the whole optional local
            // field rather than relying on a truncated caster set.
            if (!list.changed || list.count >= packetCapacity) {
                list.cut = list.count = 0;
            }
            if (k != 0) {
                list.cut = 0;
            }
            if (list.cut) {
                outcrop.prepare(cmd, frame, &push, list.cut, base, patchCells * patchCells * 6);
            }
            beginPage(cmd, depth, k, !initialized);
            initialized = true;
            refreshed = true;
            host.bind(cmd, frame, &push);
            vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
            vkCmdDrawIndexed(cmd, patchCells * patchCells * 6, list.count - list.cut, 0, 0,
                             base + list.cut);
            if (list.cut) {
                outcrop.draw(cmd, frame, &push, &detail);
            }
            vkCmdEndRendering(cmd);
        }
        projection.centre[k] = pack(camera.eye - page.centre, 1. / radius);
    }
    depth.transition(cmd, sampled);
    return refreshed;
}
} // namespace fly
