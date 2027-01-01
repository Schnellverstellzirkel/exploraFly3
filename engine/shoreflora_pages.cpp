#include "shoreflora.hpp"
#include <stdexcept>

namespace fly::shore {
namespace {
constexpr int treeLevel = 2;
constexpr int block = patchSide * (1 << treeLevel) * int(gridStep);
constexpr int regionPages = int(regionWidth) / pageMetres;
constexpr int cacheSide = 12;
constexpr int levels = 6;
constexpr double margin = 14;
constexpr double maxRange = chartRange;
static_assert(block == 160 && regionPages == 320 && pageMetres == 128);
static_assert(2 * maxRange + 2 * pageMetres < cacheSide * pageMetres);
static_assert(1124 + 325 + 151 * (levels - 2) <= maxGroups);
static_assert(62832 + 16032 + pi * 45.42 * 45.42 * (levels - 2) < maxInstances - chartLimit);

inline double squared(double x) {
    return x * x;
}

PageBounds page(const Terrain &field, const Tiles &tiles, int x, int y, double eyeZ, double reach) {
    int col = x / regionPages, row = y / regionPages;
    if (field.regions.at(col, row) > Region::olden) {
        return {};
    }
    int left = (x % regionPages) * pageMetres, bottom = (y % regionPages) * pageMetres;
    const auto &tree = tiles.trees[row * (field.width / gridSide) + col];
    Range h;
    // At most four 160m nodes. Bounds include the shared border samples.
    for (int j = bottom / block; j <= (bottom + pageMetres - 1) / block; ++j) {
        for (int i = left / block; i <= (left + pageMetres - 1) / block; ++i) {
            h.add(tree.at(treeLevel, i, j));
        }
    }
    if (h.hi <= 2048) {
        return {};
    }
    double lo = std::max(0., altitude(h.lo)) - margin;
    double hi = altitude(h.hi) + margin;
    if (eyeZ < lo - reach || eyeZ > hi + reach) {
        return {};
    }
    return {float(lo), float(hi)};
}
} // namespace

uint32_t select(const Terrain &field, const Tiles &tiles, const Camera &camera, VkExtent2D size,
                double density, Parameters &params, std::span<Group, maxGroups> groups,
                bool *nearby, bool heath) {
    params = {};
    if (nearby) {
        *nearby = false;
    }
    if (!size.width || !size.height || field.width < gridSide || field.height < gridSide) {
        return 0;
    }
    auto eye = camera.eye - field.origin;
    const double aspect = double(size.width) / size.height;
    const double focal = .5 * size.height / std::tan(.5 * camera.verticalFov);
    // Finest terrain spacing is 2.5 m. End all geometry inside the
    // uncollapsed portion, including the other vertices of its triangle.
    double reach = std::min(maxRange, 1.75 * density);
    double scale = std::clamp(focal / 5., 48., 110.);
    reach = std::min(reach, 6.4 * scale);
    // One mature 65 cm crown filling 18 pixels. The displacement
    // chart and light masks share the same 70 metre outer support.
    double branches = heath ? std::min({reach, 70., .65 * focal / 18.}) : 0.;
    if (!(reach > 0 && eye.z > -reach - margin && eye.z < 3968. + reach + margin)) {
        return 0;
    }
    // A projecting bank can be visible even when the ordinary deposit
    // tiles are empty. Both streams must retain the same LOD envelope.
    params = {pageEye(field.origin, camera.eye),
              {float(reach), float(scale), 1.f / size.width, 1.f / size.height}};
    auto start = [&](double v) { return std::max(0, int(std::floor((v - reach) / pageMetres))); };
    auto end = [&](double v, int n) {
        return std::min(n * regionPages / gridSide - 1, int(std::floor((v + reach) / pageMetres)));
    };
    int left = start(eye.x), bottom = start(eye.y);
    int w = end(eye.x, field.width) - left + 1, h = end(eye.y, field.height) - bottom + 1;
    if (w <= 0 || h <= 0) {
        return 0;
    }
    std::array<PageBounds, cacheSide * cacheSide> bounds;
    PageBounds all{1.e6f, -1.e6f};
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            auto b = page(field, tiles, x + left, y + bottom, camera.eye.z, reach);
            bounds[y * w + x] = b;
            if (b.maxZ >= b.minZ) {
                all.minZ = std::min(all.minZ, b.minZ);
                all.maxZ = std::max(all.maxZ, b.maxZ);
            }
        }
    }
    if (all.minZ > all.maxZ) {
        return 0;
    }
    PageGrid grid{field.origin + V3{double(left * pageMetres), double(bottom * pageMetres), 0}, w,
                  h, bounds, all};
    uint32_t count = 0;
    forVisiblePages(grid, camera, aspect, reach, margin, [&](uint32_t index) {
        int x = left + int(index) % w, y = bottom + int(index) / w;
        auto envelope = bounds[index];
        double dz = std::max({camera.eye.z - envelope.maxZ, envelope.minZ - camera.eye.z, 0.});
        double dx = std::max(0., std::abs((x + .5) * pageMetres - eye.x) - .5 * pageMetres);
        double dy = std::max(0., std::abs((y + .5) * pageMetres - eye.y) - .5 * pageMetres);
        double nearest = squared(dx) + squared(dy) + squared(dz);
        if (nearby && nearest <= squared(70.01)) {
            *nearby = true;
        }
        for (int level = levels - 1; level >= 0; --level) {
            int span = 4 << level;
            double radius =
                std::max(std::min(reach, span * .05 * scale), level <= 2 ? branches : 0.) + .001;
            if (nearest > squared(radius)) {
                continue;
            }
            int n = pageMetres / span;
            auto low = [&](int p, double v) {
                return std::max(p * n, int(std::floor((v - radius) / span)));
            };
            auto high = [&](int p, double v) {
                return std::min((p + 1) * n - 1, int(std::floor((v + radius) / span)));
            };
            for (int j = low(y, eye.y); j <= high(y, eye.y); ++j) {
                double a = std::max(0., std::abs((j + .5) * span - eye.y) - .5 * span);
                double rest = squared(radius) - squared(a) - squared(dz);
                if (rest < 0.) {
                    continue;
                }
                for (int i = low(x, eye.x); i <= high(x, eye.x); ++i) {
                    double b = std::max(0., std::abs((i + .5) * span - eye.x) - .5 * span);
                    if (squared(b) > rest) {
                        continue;
                    }
                    if (count >= maxGroups) {
                        throw std::runtime_error("Scree page limit exceeded");
                    }
                    groups[count++] = {uint32_t(i << level) | (uint32_t(j << level) << 16),
                                       uint32_t(level)};
                }
            }
        }
    });
    return count;
}
} // namespace fly::shore
