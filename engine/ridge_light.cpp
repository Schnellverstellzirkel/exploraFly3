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
    double radius, reach;
    const Terrain &field;
    const joint::Exposure &exposure;
    Patch *packet;
    int capacity;
    int count{}, cut{};
    bool changed{};

    // Test the full sheared slab along the shaft, including blockers
    // outside the lens. Range includes lateral slip and residual height.
    bool intersects(V3 p, double half, double dz) const {
        auto crosses = [&](V3 n, double extent) {
            return std::abs(dot(n, p)) <= extent + (std::abs(n.x) + std::abs(n.y)) * (half + 12.) +
                                              std::abs(n.z) * (dz + 16.);
        };
        return crosses(basis.forward, reach) && crosses(basis.right, radius) &&
               crosses(basis.up, radius);
    }
    void visit(const PatchTree &tree, V3 centre, int level, int i, int j) {
        if (count >= capacity) {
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
        changed |= movable || field.grades.pageOffset(x * 4, y * 4) != 0;
        packet[count++] = {float(x), float(y), .25f, 0.f};
        if (movable) {
            std::swap(packet[cut++], packet[count - 1]);
        }
    }
};

// Integrate the surviving fraction of a growing cone. A silhouette
// crossing a single centre ray can otherwise move several pages at once.
// This only directs cache residency. Shadow visibility is tested in 3D.
double sight(const Terrain &field, const Camera &camera, double slope, double limit) {
    double depth = 0., open = 1.;
    for (double d = gridStep * .5; d <= limit; d += gridStep) {
        Point p = camera.eye + camera.axes.forward * d;
        double dh = p.z - field.elevation(p.x, p.y);
        double radius = gridStep + slope * d;
        double t = std::clamp(.5 + .5 * dh / radius, 0., 1.);
        if (t <= 0.) {
            break;
        }
        open = std::min(open, t * t * (3. - 2. * t));
        depth += open * gridStep;
    }
    return depth;
}

void beginPage(VkCommandBuffer cmd, Image &target, int column, int row, bool clear) {
    beginDrawing(cmd, nullptr, &target, clear);
    VkRect2D rect{{column * RidgeLight::side, row * RidgeLight::side},
                  {RidgeLight::side, RidgeLight::side}};
    if (!clear) {
        VkClearAttachment erase{VK_IMAGE_ASPECT_DEPTH_BIT};
        VkClearRect page{rect, 0, 1};
        vkCmdClearAttachments(cmd, 1, &erase, 1, &page);
    }
    VkViewport vp{float(rect.offset.x),
                  float(rect.offset.y),
                  float(rect.extent.width),
                  float(rect.extent.height),
                  0,
                  1};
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
    depth.create(gpu, {side * edge * count, side * edge}, VK_FORMAT_D16_UNORM,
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
                        const Tiles &tiles, const Camera &camera, double aspect, V3 light,
                        Outcrops &outcrop, Buffer &instances, const Buffer &indices,
                        RidgeFrame &projection) {
    if (!depth.view) {
        return false;
    }
    projection = {};
    bool refreshed = false;
    V3 sun = unit(light);
    const bool reset = norm2(direction - sun) > 1.e-12;
    if (reset) {
        for (auto &grid : pages) {
            for (auto &row : grid) {
                for (auto &page : row) {
                    page = {};
                }
            }
        }
        direction = sun;
    }
    V3 right = unit(cross(zenith, sun), east);
    Axes basis{right, sun, cross(sun, right)};
    // Enclose a lens cone in a sun-facing window. The ring origin is
    // rounded to a whole page, leaving a guaranteed radius of 1.5 pages.
    // For ordinary lenses the blend then depends on distance from the
    // eye, independent of which way the pilot happens to be looking.
    auto optics = camera.lens(aspect);
    double slope = std::hypot(optics.right.w * (1. + std::abs(optics.offset.x)),
                              optics.up.w * (1. + std::abs(optics.offset.y)));
    double cosine = 1. / std::sqrt(1. + slope * slope);
    constexpr double guard = 1.45;
    double near = std::min(1.05, guard / slope);
    double far = near * cosine + std::sqrt(guard * guard - near * near * (1. - cosine * cosine));
    // A telephoto lens can fill its field from several kilometres away.
    // Spend the outer pages on that surface when it is resolved.
    double zoom = std::clamp((.55 - slope) / .37, 0., 1.);
    double focus =
        zoom > 0. && sun.z > 0.
            ? sight(field, camera, slope, std::min(1.75 * maxViewDensity, 192. * 1.42 / slope))
            : 0.;
    zoom *= zoom * (3. - 2. * zoom);
    projection.right = pack(basis.right, 1. / (far * far));
    projection.up = pack(basis.up, 1. / (far * far));
    V3 eye = basis.local(camera.eye - field.origin);
    uint32_t base = 3 * maxPatches;
    auto packet = static_cast<Patch *>(instances.ptr) + frame * storageCount;

    for (int k = 0; k < count && sun.z > 0.; ++k) {
        // Each page spans 60 or 192 m on the plane facing the sun,
        // with a depth ten times its width. XY and depth can slide
        // independently. The grid origin never follows the eye.
        const double span = k ? 192. : 60.;
        const double radius = (.5 + 1. / (side - 2)) * span;
        const double reach = 5. * span;
        // The inner ring stays with the pilot even when they zoom.
        // Slide the outer window to the optically resolved distance.
        double shift = k ? zoom * std::max(0., focus / span - near) : 0.;
        double d = near + shift;
        if (k != 0) {
            double extent = std::max(far, std::min(far + 3. * shift, 1.49 / slope));
            projection.up.w = float(1. / (extent * extent));
        }
        V3 aim = eye / span + basis.local(camera.axes.forward) * d;
        int left = int(std::round(aim.x)) - edge / 2, bottom = int(std::round(aim.z)) - edge / 2;
        auto look = eye / span - aim;
        int depthOrigin = int(std::round(aim.y / 2.)) * 2;
        projection.centre[k] = pack({look.x, look.z, eye.y / span - depthOrigin}, 1. / span);
        projection.offset[k] = {float(aim.x - left), float(aim.z - bottom), float(left & 3),
                                float(bottom & 3)};
        struct Miss {
            int i, j;
            double distance;
        };
        Miss misses[edge * edge];
        int n = 0;
        auto at = [&](int i, int j) -> Page & {
            return pages[k][(j + bottom) & 3][(i + left) & 3];
        };
        auto valid = [&](const Page &page, int x, int y) {
            return page.valid && page.x == x && page.y == y;
        };
        for (int j = 0; j < edge; ++j) {
            for (int i = 0; i < edge; ++i) {
                auto &page = at(i, j);
                int x = left + i, y = bottom + j;
                if (valid(page, x, y) && std::abs(aim.y - page.z) < 2.5) {
                    continue;
                }
                // The inner cells must be ready before those about to enter
                // the feathered margin. Never expose a stale physical slot.
                double dx = x + .5 - aim.x, dy = y + .5 - aim.z;
                misses[n++] = {i, j, dx * dx + dy * dy};
            }
        }
        int limit = reset ? n : std::min(n, 1);
        for (int m = 0; m < limit; ++m) {
            if (limit < n) {
                auto closest = std::min_element(
                    misses + m, misses + n, [](Miss a, Miss b) { return a.distance < b.distance; });
                std::iter_swap(closest, misses + m);
            }
            int i = misses[m].i, j = misses[m].j;
            int x = left + i, y = bottom + j, z = depthOrigin;
            Point centre = field.origin + basis.world(V3{x + .5, double(z), y + .5} * span);
            int capacity = storageCount - int(base);
            if (capacity <= 0) {
                break;
            }
            Casters list{basis, radius, reach, field, *outcrop.exposure, packet + base, capacity};
            for (auto &tree : tiles.trees) {
                auto p = field.origin + V3{tree.x * gridStep, tree.y * gridStep, 0.};
                list.visit(tree, centre - p, rootLevel, 0, 0);
            }
            // Leave overflow pending for the next command buffer.
            if (list.count >= capacity) {
                break;
            }
            at(i, j) = {x, y, z, true, !list.changed};
            if (!list.changed) {
                continue;
            }
            Lens lens{pack(basis.right, radius), pack(sun, reach), pack(basis.up, radius)};
            Push push{lens,
                      relativeGrid(field, centre),
                      {k ? 1.f : 2.f, 0.f, -1.f, float(base)},
                      pack(outcrop.exposure->gain)};

            if (list.cut) {
                outcrop.prepare(cmd, frame, &push, list.cut, base, patchCells * patchCells * 6);
            }
            beginPage(cmd, depth, edge * k + (x & 3), y & 3, !initialized);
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
            base += list.count;
        }
        for (int j = 0; j < edge; ++j) {
            for (int i = 0; i < edge; ++i) {
                auto &page = at(i, j);
                int offset = page.z - depthOrigin;
                if (valid(page, left + i, bottom + j) && !page.empty && std::abs(offset) < 10) {
                    projection.slabs[k][j] |= uint32_t(offset + 128) << (8 * i);
                }
            }
        }
    }
    depth.transition(cmd, sampled);
    return refreshed;
}
} // namespace fly
