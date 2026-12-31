#include "shoreflora_chart.hpp"
#include "contact.detail.hpp"
#include "lanes.hpp"
#include "survey.hpp"
#include "villages_clearance.hpp"
#include <numeric>

namespace fly::shore {
namespace {
uint32_t scramble(uint32_t s) {
    auto x = s * 747796405u + 2891336453u;
    x = ((x >> ((x >> 28) + 4)) ^ x) * 277803737u;
    return x ^ (x >> 22);
}

struct Random {
    uint32_t key;

    uint32_t word() { return scramble(key += 0x9e3779b9u); }
    double get() { return (word() + .5) / 4294967296.; }
    double signedUnit() { return get() * 2. - 1.; }
};

double ease(double a, double b, double x) {
    return erosion::detail::ease(std::clamp((x - a) / (b - a), 0., 1.));
}

uint32_t axis(V3 v) {
    auto encode = [](double x) { return uint32_t(int(std::round(x * 127.))) & 255; };
    return encode(v.x) | (encode(v.y) << 8) | (encode(v.z) << 16);
}

// Intersect the actual fourteen support planes with the line through
// the anchor. Caps overlap this interval so even a tapered fracture
// rests on solid stone. A normal pointing down finds the lower face.
double support(const Library &mesh, const Block &block, V3 direction) {
    auto n = block.axes().local(direction);
    double limit = 1.;
    for (int i = 0; i < shapePlanes; ++i) {
        auto p = mesh.planes[shapePlanes * block.variant() + i];
        double d = dot(p.xyz(), n);
        if (d > 0.) {
            limit = std::min(limit, p.w / d);
        }
    }
    return limit * block.diameter();
}

struct Formation {
    const Terrain &field;
    const ContactLakes &lakes;
    const Survey &survey;
    std::span<const uint32_t> lanes;
    Chart &chart;
    int region;
    V3 origin;
    contact::VertexCache vertices{field, {&lakes}};

    // Sample the finest SW-NE facets, including their submerged part.
    // The sea clips at zero, while elevated water follows those facets.
    double ground(V3 p) const {
        int i = int(p.x / contact::spacing), j = int(p.y / contact::spacing);
        auto surface = contact::Patch(field, i / contact::cuts, j / contact::cuts)
                           .cell(i % contact::cuts, j % contact::cuts, vertices);
        return surface.height(p.x - i * contact::spacing, p.y - j * contact::spacing);
    }

    // Work in island metres before quantising to the shared page lattice.
    bool clear(V3 local, double radius) const {
        return local.x > 10 && local.y > 10 && local.x < regionWidth - 20 &&
               local.y < regionWidth - 20 &&
               (lanes.empty() || lanes::clearance(lanes, region, local.x, local.y) > radius) &&
               village::clearance(survey.clearance, region, local.x, local.y) > radius;
    }

    void flake(const Block &rock, uint32_t key, Random &rng) {
        // Aim at the broken end of a layer or scour its upper surface.
        // Set the daughter centre strictly inside its mother's hull.
        // This is a true volume overlap, even across a vertical cut.
        auto basis = rock.axes();
        auto v = unit(basis.world({rng.signedUnit(), rng.signedUnit() * .72,
                                   .13 + .32 * rng.signedUnit()}));
        auto hit = support(chart.mesh, rock, v);
        auto local = rock.offset() + v * (hit * (.83 + .14 * rng.get()));
        auto pos = axis(local / rock.width);
        double roll = .22 * rng.signedUnit(), pitch = .29 * rng.signedUnit();
        auto twist = orientation(.33 * rng.signedUnit(), pitch, roll);
        auto child = rock;
        child.seed = key;
        auto size = unsigned(255. * (.24 + .42 * rng.get()));
        child.tangent = axis(basis.world(twist.right)) | (pos << 24);
        child.normal = axis(basis.world(twist.up)) | ((pos & 65280) << 16);
        child.shore = (rock.shore & 0xffff0000u) | ((pos >> 8) & 65280) | size;
        auto c = basis.local(child.root() - rock.root());
        for (int i = 0; i < shapePlanes; ++i) {
            auto f = chart.mesh.planes[shapePlanes * rock.variant() + i];
            if (dot(f.xyz(), c) > (f.w - .002) * rock.width) {
                return;
            }
        }
        if (clear(child.root() - origin, .76 * child.diameter() + .24)) {
            chart.blocks.push_back(child);
        }
    }

    void joint(const Block &rock) {
        chart.blocks.push_back(rock);
        if (rock.width < 1.15 || rock.variant() < 64) {
            return;
        }
        Random rng{rock.seed ^ (rock.x * 0x9e3779b9u) ^ (rock.y * 0x68e31da5u)};
        int count = 2 + int(3. * rng.get() + .48 * rock.width);
        for (int i = 0; i < count; ++i) {
            uint32_t key = (rock.seed & ~127u) | 64u | (rng.word() & 31u);
            flake(rock, key, rng);
        }
    }

    void piece(Random &rng, V3 p, double width, Axes axes, uint32_t key, double level,
               double marine, bool stacked) {
        if (!clear(p, .76 * width + .24)) {
            return;
        }
        auto xy = p + origin;
        Block rock{uint32_t(xy.x * 512.), uint32_t(xy.y * 512.), 0.f, float(width),
                   axis(axes.right), axis(axes.up), key};
        rock.bed = float(ground(rock.base()));
        double w = rock.bed - level;
        if (w < -.38 * width || w > .33 * width + .52) {
            return;
        }
        // The lower half carries shape offsets and scale until the
        // lighting pass replaces it with per-frame photometry.
        rock.shore = (unsigned(std::round((w + 8.) * 128.)) << 16) |
                     (unsigned(std::round(marine * 31.)) << 27) | 255u;
        joint(rock);
        if (!stacked) {
            return;
        }
        // Cross the two joint systems slightly. Place the upper block
        // using both face heights, never nominal half-widths.
        Block cap = rock;
        cap.seed = (key & ~127u) | 64u | (rng.word() & 31u);
        if (rock.variant() == cap.variant()) {
            cap.seed ^= 1u;
        }
        double pitch = .095 * rng.signedUnit();
        auto skew = orientation(.21 * rng.signedUnit(), pitch);
        cap.tangent = axis(axes.world(skew.right));
        cap.normal = axis(axes.world(skew.up));
        double span = support(chart.mesh, rock, zenith) + support(chart.mesh, cap, -zenith);
        double rise = span * (.58 + .17 * rng.get());
        unsigned lift = unsigned(std::round(rise * 127. / width));
        cap.shore |= std::min(lift, 127u) << 8;
        joint(cap);
    }

    void bank(int x, int y, const double (&d)[4], bool lake, uint16_t cover) {
        // Dry is positive. Locate the contour on the four surveyed
        // edges. On a saddle, use one connected branch, never the gap
        // between the two dry corners.
        V3 points[4];
        int n = 0;
        auto edge = [&](int a, int b, V3 start, V3 step) {
            if ((d[a] > 0.) != (d[b] > 0.)) {
                points[n++] = start + step * (d[a] / (d[a] - d[b]));
            }
        };
        edge(0, 1, {}, east);
        edge(1, 3, east, north);
        edge(3, 2, east + north, -east);
        edge(2, 0, north, -north);
        if (n < 2) {
            return;
        }
        Random rng{uint32_t(x) * 0x94d049bbu + uint32_t(y) * 0x68e31da5u +
                   uint32_t(region) * 0xb5297a4du};
        int k = n == 4 && rng.get() < .5 ? 2 : 0;
        V3 chord = points[k + 1] - points[k];
        double lengthFactor = length(chord);
        if (lengthFactor < .12) {
            return;
        }
        auto q = points[k] + (.13 + .74 * rng.get()) * chord;
        V3 p{(x + q.x) * gridStep, (y + q.y) * gridStep, 0};
        double mixed = d[0] - d[1] - d[2] + d[3];
        V3 grad{d[1] - d[0] + mixed * q.y, d[2] - d[0] + mixed * q.x, 0};
        auto uphill = unit(grad);
        auto side = cross(uphill, zenith);
        auto height = [&](double s) {
            auto a = field.origin + (origin + p + s * uphill);
            return field.elevation(a.x, a.y);
        };
        // Oldevatnet shares the sea datum. Match the dilution profile
        // of the game water in the artificial outer shelf of this tile.
        double marine = lake ? 0. : 1.;
        if (!lake && region == int(Region::olden)) {
            auto a = p - V3{regionWidth * .5, regionWidth * .5, 0};
            auto b = hadamard(a, a);
            double margin = .5 * regionWidth - std::sqrt(length(b));
            marine = 1. - ease(350., 9800., margin);
        }
        double level = lake ? height(-12.) : 0.;
        double slope = std::max((height(17.) - level) / 17., (height(52.) - level) / 65.);
        double relief = ease(.045, .72, slope);
        double snow = double((cover >> 8) & 15) / 15.;
        double grass = double((cover >> 4) & 15) / 15.;
        double crown = double(cover >> 12) / 15.;
        auto noise = [&](double spacing, unsigned seed) {
            return erosion::detail::noise<false>(p.x / spacing, p.y / spacing, seed).x;
        };
        // Common joint strike and exposure persist along a reach. Leave
        // sheltered, vegetated coves and low alluvial fans largely open.
        double pocket = ease(-.45, .46, .71 * noise(46., 64) + .29 * noise(19., 51));
        double habitat = (1. - ease(.32, .94, snow)) * (1. - .76 * ease(.12, .78, crown)) *
                         (1. - .71 * ease(.28, .81, grass));
        double probability = (.32 + .27 * marine) + .92 * relief;
        probability *= (.15 + 1.21 * pocket) * habitat * std::min(1.25, lengthFactor);
        if (rng.get() > probability) {
            return;
        }
        // Correct the bilinear chord against the actual triangle mesh.
        // On steep banks this keeps the lead block straddling the cut.
        if (!lake) {
            auto root = origin + p;
            double h = ground(root);
            double grade = (ground(root + uphill) - ground(root - uphill)) * .5;
            if (grade > .012) {
                p -= std::clamp(h / grade, -2.5, 2.5) * uphill;
            }
        }
        double fieldScale = (.56 + .44 * pocket) * (.58 + .42 * relief);
        double width = (5.55 + 1.80 * marine) * fieldScale * (.50 + .50 * rng.get());
        double strike = 1.35 * noise(132., 77) + .29 * rng.signedUnit();
        double dip = .28 * noise(64., 24) + .23 * relief + .085 * rng.signedUnit() +
                     .24 * std::atan(std::max(0., slope));
        double roll = .29 * noise(95., 33);
        double heading = std::atan2(uphill.x, uphill.y) + strike;
        auto axes = orientation(heading, dip, roll);
        // Same optical family across a fracture set, finer breaks among
        // the toe fragments. The marine flag is independent of datum.
        uint32_t tint = rng.word() & 0xffffff00u;
        // Thick shoulders back the overhangs on steep walls. The broken
        // upper leaves and edge fragments use only the thinner family.
        auto slab = [&] { return tint | 192u | (rng.word() & 63u); };
        bool stacked = rng.get() < .24 + .49 * relief;
        piece(rng, p, width, axes, slab() | (relief > .35 ? 32u : 0u), level, marine, stacked);
        int pieces = 2 + int(4. * rng.get() + 2. * pocket);
        for (int j = 0; j < pieces; ++j) {
            bool rib = j < 2 || rng.get() < .23;
            double sign = (j & 1) ? -1. : 1.;
            double pieceWidth = width * (rib ? .51 + .49 * rng.get() : .103 + .31 * rng.get());
            double along = sign * (.32 + .51 * rng.get()) * (1. + j * .074);
            double inward = rib ? .48 * rng.signedUnit() : -.37 + .62 * rng.signedUnit();
            // The shallow apron can emerge as a separate skerry, whereas
            // the deep side of a fjord wall cuts off the submerged toe.
            auto offset = (rib ? axes.right : side) * along + uphill * inward;
            offset.z = 0.;
            auto local = p + offset * width;
            // Keep the rib on the contour as it bends. Following the
            // original dip straight across a ravine pins thin ledges to
            // the dry wall and loses the bed behind their dark underside.
            if (rib && !lake) {
                auto centre = local + origin;
                double grade = .5 * (ground(centre + uphill) - ground(centre - uphill));
                if (grade > .04) {
                    double target = std::clamp(inward * width * grade, -.07 * pieceWidth,
                                               .20 * pieceWidth);
                    double correction = std::clamp((ground(centre) - target) / grade,
                                                   -.5 * width, .5 * width);
                    local -= uphill * correction;
                }
            }
            double twist = roll + .14 * rng.signedUnit(), pitch = dip + .105 * rng.signedUnit();
            auto basis = orientation(heading + (rib ? .18 : 2.) * rng.signedUnit(), pitch, twist);
            uint32_t chip = rng.word();
            uint32_t key = rib ? slab() : (chip & ~255u) | 128u | (chip % 48u);
            piece(rng, local, pieceWidth, basis, key, level, marine, false);
        }
        // Traction moves the small, often rounded class farther down
        // the beach. Sample the shallow apron in fans, keeping deep,
        // plunging banks and lake interiors free of loose floaters.
        if (width < 2. || slope > 1.05) {
            return;
        }
        int chips = 3 + int((.55 + .45 * pocket) * 11. * rng.get());
        for (int j = 0; j < chips; ++j) {
            double run = rng.signedUnit(), fall = rng.get();
            double across = lake ? .12 * (fall - .5) : .064 + .39 * fall;
            auto local = p + (side * run - uphill * across) * width;
            double size = (.17 + width * (.065 + .18 * rng.get())) * (1. - .52 * fall);
            auto centre = local + origin;
            double h = ground(centre) - level;
            if (!lake && (h < -.14 * size || h > .18 * size)) {
                double grade = .5 * (ground(centre + uphill) - ground(centre - uphill));
                if (grade > .04) {
                    double correction = (h - (.2 - .35 * fall) * size) / grade;
                    local -= uphill * std::clamp(correction, -.39 * width, .39 * width);
                    h = ground(local + origin) - level;
                }
            }
            if (h < -.23 * size || h > .41 * size) {
                continue;
            }
            double spin = heading + 2.6 * rng.signedUnit(), pitch = .23 * rng.signedUnit();
            auto basis = orientation(spin, pitch, .19 * rng.signedUnit());
            uint32_t chip = rng.word();
            auto id = fall > .46 ? 48u + (chip & 15u) : chip % 48u;
            piece(rng, local, size, basis, (chip & ~255u) | 128u | id, level, marine, false);
        }
    }

    void run() {
        // Recreate only two rows of the binomial mask from the resident
        // flood spans. The same .448 contour separates lake from land
        // in hydroedge.glsl. Skip the artificial outside survey border.
        auto &land = survey.cells[region];
        int x0 = int(origin.x / gridStep), y0 = int(origin.y / gridStep);
        std::array<uint8_t, gridSide> wet[2]{};
        auto row = [&](int y) {
            auto &dst = wet[y & 1];
            dst.fill(0);
            if (lakes.row.empty()) {
                return;
            }
            for (int j = y - 2; j <= y + 2; ++j) {
                for (auto k = lakes.row[y0 + j]; k < lakes.row[y0 + j + 1]; ++k) {
                    int l = lakes.spans[k].left - x0, r = lakes.spans[k].right - x0;
                    if (l >= 0 && r <= gridSide) {
                        resident::addRun(dst.data(), gridSide, l, r, y - j);
                    }
                }
            }
        };
        row(3);
        for (int y = 3; y < gridSide - 4; ++y) {
            row(y + 1);
            auto a = field.values.data() + (y + y0) * field.width + x0;
            auto b = a + field.width;
            auto &u = wet[y & 1], &v = wet[(y + 1) & 1];
            for (int x = 3; x < gridSide - 4; ++x) {
                auto above = [](auto sw, auto se, auto nw, auto ne, int threshold) {
                    return (sw > threshold) + (se > threshold) + (nw > threshold) + (ne > threshold);
                };
                int shore = above(a[x], a[x + 1], b[x], b[x + 1], 2048);
                if (shore == 0) {
                    continue;
                }
                if (shore != 4) {
                    bank(x, y, {altitude(a[x]), altitude(a[x + 1]), altitude(b[x]), altitude(b[x + 1])},
                         false, land[y * gridSide + x]);
                    continue;
                }
                auto flooded = above(u[x], u[x + 1], v[x], v[x + 1], 114);
                if (flooded > 0 && flooded < 4) {
                    constexpr double edge = .448 * 255;
                    bank(x, y, {edge - u[x], edge - u[x + 1], edge - v[x], edge - v[x + 1]},
                         true, land[y * gridSide + x]);
                }
            }
        }
    }
};
} // namespace

void Chart::build(const Terrain &field, const ContactLakes &lakes, const Survey &survey,
                  std::span<const uint32_t> roads) {
    mesh = fractures();
    overflow = 0;
    blocks.clear();
    banks.clear();
    row.assign(field.height * int(gridStep) / pageMetres + 1, 0);
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            auto r = field.regions.at(x, y);
            if (r <= Region::olden && survey.cells[int(r)].size() == gridArea) {
                Formation{field, lakes, survey, roads, *this, int(r),
                          V3{x * regionWidth, y * regionWidth, 0}}
                    .run();
            }
        }
    }
    // Limit a pathological, highly crenellated survey once. Keep the
    // larger formations first. Stable ordering preserves the buried
    // pivot ahead of all dependent pieces when the last one is clipped.
    constexpr int side = int(regionWidth) / (pageMetres * zonePages);
    auto zone = [](const Block &b) {
        return (b.y >> 16) / zonePages * (4 * side) + (b.x >> 16) / zonePages;
    };
    std::vector<unsigned> counts(16 * side * side);
    for (auto &b : blocks) {
        ++counts[zone(b)];
    }
    if (*std::max_element(counts.begin(), counts.end()) > zoneLimit) {
        std::stable_sort(blocks.begin(), blocks.end(), [](const Block &a, const Block &b) {
            return a.width > b.width;
        });
        std::fill(counts.begin(), counts.end(), 0);
        auto tail = std::remove_if(blocks.begin(), blocks.end(), [&](const Block &b) {
            return ++counts[zone(b)] > zoneLimit;
        });
        overflow = uint32_t(blocks.end() - tail);
        blocks.erase(tail, blocks.end());
    }
    // No new blocks after settlement. Release the growth allowance before
    // sorting so the immutable chart carries only the surviving records.
    blocks.shrink_to_fit();
    std::stable_sort(blocks.begin(), blocks.end(), [](const Block &a, const Block &b) {
        return a.page() < b.page();
    });
    unsigned out = 0;
    for (auto b : blocks) {
        if (banks.empty() || banks.back().key != b.page()) {
            banks.push_back({b.page(), out, 0, 1.e6f, -1.e6f});
            ++row[(b.page() >> 16) + 1];
        }
        auto &page = banks.back();
        page.low = std::min(page.low, float(b.root().z - blockRadius));
        page.high = std::max(page.high, float(b.root().z + blockRadius));
        ++page.count;
        ++out;
    }
    std::partial_sum(row.begin(), row.end(), row.begin());
}

unsigned Chart::gather(Point origin, const Camera &camera, double aspect, double reach,
                       Block *out) const {
    reach = std::min(reach, chartRange);
    auto eye = camera.eye - origin;
    V3 span{reach, reach, reach};
    page_detail::Plane planes[5];
    page_detail::cameraPlanes(camera, aspect, .08, planes);
    unsigned count = 0;
    query(eye - span, eye + span, [&](Bank page, std::span<const Block> values) {
        double centreZ = .5 * (page.low + page.high);
        V3 centre{((page.key & 65535) + .5) * pageMetres, ((page.key >> 16) + .5) * pageMetres,
                  centreZ};
        for (auto &[n, d] : planes) {
            double extent = (std::abs(n.x) + std::abs(n.y)) * (.5 * pageMetres + blockRadius) +
                            std::abs(n.z) * (page.high - centreZ);
            if (dot(n, centre - eye) + d + extent < 0) {
                return;
            }
        }
        for (auto b : values) {
            double r = std::min(reach, 165. * b.width);
            if (norm2(b.base() - eye) <= r * r) {
                out[count++] = b;
            }
        }
    });
    return count;
}
} // namespace fly::shore
