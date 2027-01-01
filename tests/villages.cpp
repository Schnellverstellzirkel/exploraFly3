#include "villages.hpp"
#include "driveway.hpp"
#include "villages_footing.hpp"
#include "villages_land.hpp"
#include "views.hpp"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <chrono>
#include <vector>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

using Districts = std::array<village::District, 2>;

void landUse(Districts &maps) {
    for (auto path : {"assets/missing-holdings", "assets/olden.efb"}) {
        bool caught = false;
        try {
            village::readDistricts(maps, path);
        } catch (const std::runtime_error &) {
            caught = true;
        }
        require(caught, "Missing or malformed land-use asset accepted");
    }
    village::readDistricts(maps);
    using D = village::District;
    require(maps[1].land(6400, 7890) == D::quarry, "Sandnes pit absent");
    for (const auto &d : maps) {
        for (auto run : d.runs) {
            auto metres = [](unsigned cell) { return cell * 8. + 4. - 20480.; };
            double y = metres(run.row);
            require(d.land(metres(run.west), y) == run.use &&
                        d.land(metres(run.east - 1), y) == run.use,
                    "Broken land run");
        }
    }
}

void evidence(const Villages &town, const village::District &district, unsigned prefix) {
    unsigned measured = 0, inferred = 0;
    for (auto &roof : town.roofs) {
        double x = roof.anchor.x, y = roof.anchor.y;
        double a = .125 * (roof.dimension & 255), b = .125 * ((roof.dimension >> 8) & 255);
        require(district.land(x, y, std::hypot(a, b)) < village::District::reserved,
                "Settlement in incompatible land use");
        if (prefix) {
            --prefix; // Oldedalen's earlier, independent survey
            continue;
        }
        auto use = village::Use(roof.finish & 15);
        const auto &sites = district.sites;
        auto found = std::find_if(sites.begin(), sites.end(), [&](auto r) {
            if (r.use != use) return false;
            double tolerance = use == village::Use::boat ? 6.01 : .01;
            return std::abs(r.east / 64. - x) <= tolerance &&
                   std::abs(r.north / 64. - y) <= tolerance;
        });
        require(found != sites.end(), "Building lacks a registered site of its kind");
        if (found->length) ++measured;
        else ++inferred;
    }
    require(measured > 500 && inferred > 150, "Incomplete survey or missing rural holdings");
}

void lastMetres() {
    village::Driveway plan{{}, north, 1.4};
    auto clear = [](V3, V3, double, bool) { return 0.; };
    plan.offer({-12., 25.}, {12., 25.}, false, false);
    auto through = plan.solve(clear);
    require(!through.shared && !through.turns && through.end.y == 25., "Straight driveway");
    auto detour = plan.solve([](V3 a, V3 b, double radius, bool) {
        V3 mid{0., 12.5}, v = b - a;
        double t = std::clamp(dot(mid - a, v) / norm2(v), 0., 1.);
        return length(a + t * v - mid) < 2.5 + radius ? 1.e12 : 0.;
    });
    require(detour.turns && std::abs(detour.bend.x) > 4., "Drive through obstacle");
    plan.offer({6., 2.}, {6., 25.}, true, false);
    require(plan.solve(clear).shared, "Share existing driveway");
    auto blocked = plan.solve([](V3, V3, double, bool) { return 1.e12; });
    require(blocked.score >= 1.e10, "Path without safe construction");
}

struct alignas(16) Built {
    F4 offset;
    uint32_t axis, shape, finish, key;
};

static_assert(sizeof(Built) == 32);
std::vector<Built> data;

double rise(const Villages::Building &b) {
    return double(b.dimension >> 24) / 16.;
}

double eave(const Villages::Building &b) {
    return double((b.dimension >> 16) & 255u) / 16.;
}

void cameraCheck(Villages &town, Camera c, VkExtent2D extent, bool report) {
    auto lens = c.lens(double(extent.width) / extent.height);
    unsigned n = town.packVisible(c, extent, data.data());
    auto far = town.batches[0], near = town.batches[1];
    require(far.offset == 0 && far.count <= near.offset &&
                near.offset + near.count == town.roofs.size() && n == far.count + near.count,
            "Overlapping LOD bins");
    for (auto &roof : town.roofs) {
        auto rel = roof.anchor - c.eye;
        auto proj = rel;
        auto q = proj.x * proj.x + proj.y * proj.y;
        proj.z += (eave(roof) + rise(roof)) - q / (6371000. + std::sqrt(6371000. * 6371000. - q));
        auto screen = lens.project(proj);
        bool in =
            std::max(std::abs(screen.x), std::abs(screen.y)) <= 1 && screen.z > 0 && screen.z <= 1;
        if (!in || q > 64000. * 64000.) {
            continue;
        }
        bool found = false;
        for (auto bin : town.batches) {
            for (auto i = 0u; i < bin.count; ++i) {
                auto &g = data[bin.offset + i];
                if (g.key != roof.bounds || g.axis != roof.axis || g.shape != roof.dimension) {
                    continue;
                }
                require(length(rel - g.offset.xyz()) < .005, "Camera precision");
                found = true;
                break;
            }
        }
        require(found, "Culled a visible roof");
        if (report) {
            auto px = (screen.x + 1) * extent.width * .5;
            auto py = (screen.y + 1) * extent.height * .5;
            if (py > 570 && py < 780 && px < 495) {
                printf("roof %.1f %.1f, model %.2f %.2f %.2f, use %u, ridge %.2fm\n", px, py,
                       roof.anchor.x, roof.anchor.y, roof.anchor.z, roof.finish & 255u,
                       eave(roof) + rise(roof));
            }
        }
    }
}

void ready(const Terrain &field, Villages &town) {
    town.place(field);
    require(!town.roofs.empty(), "Expected settlement");
    double maximum = 0, worstSkirt = 0, worstFit = 0, floor = 1e10;
    for (auto &roof : town.roofs) {
        auto delta = roof.anchor.z - field.ground(roof.anchor);
        maximum = std::max(maximum, delta);
        double ux = int16_t(roof.axis) / 32767., uy = int16_t(roof.axis >> 16) / 32767.;
        V3 u{ux, uy, 0}, v = cross(zenith, u);
        require(std::abs(length(u) - 1) < .00003, "Axis encoding");
        double a = double(roof.dimension & 255u) * .125 - .29,
               b = double((roof.dimension >> 8) & 255u) * .125 - .29;
        for (int x = -12; x <= 12; ++x) {
            for (int y = -12; y <= 12; ++y) {
                auto h = field.ground(roof.anchor + u * (a * x / 12.) + v * (b * y / 12.)) -
                         roof.anchor.z;
                worstSkirt =
                    std::max(worstSkirt, -h - village::Footing::unpack(roof.support).skirt);
                worstFit = std::max(worstFit, h + .89 - eave(roof));
                floor = std::min(floor, h + village::Footing::unpack(roof.support).skirt);
            }
        }
    }
    printf("%zu roofs, terrain raise max %.3f m, min skirt %.3f m, worst top infringement %.3f m\n",
           town.roofs.size(), maximum, floor, worstFit);
    require(worstSkirt < 1e-3, "Floating foundation");
    require(worstFit < .25, "Terrain through upper wall");
}

void envelopes(const Terrain &field, const Villages &town) {
    uint32_t seed = 13501;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return double(seed >> 8) / 16777216.;
    };
    double miss = -1e9;
    unsigned tested = 0;
    for (auto &roof : town.roofs) {
        double ux = int16_t(roof.axis) / 32767., uy = int16_t(roof.axis >> 16) / 32767.;
        V3 u{ux, uy, 0}, v = cross(zenith, u);
        V3 g{int8_t(roof.finish >> 16) / 127., int8_t(roof.finish >> 24) / 127., 0};
        double a = double(roof.dimension & 255u) * .125,
               b = double((roof.dimension >> 8) & 255u) * .125;
        constexpr double radii[]{10, 16, 24, 36, 52, 74};
        double previous = 0;
        for (unsigned i = 0; i < std::size(radii); ++i) {
            double range = double((roof.bounds >> (5 * i)) & 31u) / 3.5;
            require(range >= previous, "Unordered terrain envelope");
            previous = range;
            for (int j = 0; j < 160; ++j) {
                double t = random() * 2 * pi, r = radii[i] * std::sqrt(random());
                V3 delta = u * (a * (2 * random() - 1) + r * std::cos(t)) +
                           v * (b * (2 * random() - 1) + r * std::sin(t));
                Point p = roof.anchor + delta;
                double z = field.elevation(p.x, p.y) - roof.anchor.z;
                double residual = std::abs(z - dot(g, delta));
                miss = std::max(miss, residual - range * range);
                ++tested;
            }
        }
    }
    printf("%u sloped receiver samples, max excursion outside bound %.6f m\n", tested,
           std::max(0., miss));
    require(miss < .002, "Shadow volume misses terrain");
}

void bench(Villages &town, const View &v) {
    using Clock = std::chrono::steady_clock;
    constexpr int batches = 128, n = 100;
    std::array<double, batches> us{};
    uint64_t count = 0;
    for (int j = 0; j < batches; ++j) {
        auto start = Clock::now();
        for (int i = 0; i < n; ++i) {
            Camera c = v.scene.camera;
            c.eye.x += .125 * i;
            count += town.packVisible(c, v.extent, data.data());
        }
        us[j] = std::chrono::duration<double, std::micro>(Clock::now() - start).count() / n;
    }
    std::sort(us.begin(), us.end());
    printf("Cull and pack %.1f instances per frame. p50 %.4f, p95 %.4f, p99 %.4f us per call, "
           "batches %dx%d\n",
           double(count) / (n * batches), us[64], us[120], us[126], batches, n);
}
} // namespace

int main(int argc, char **) try {
    lastMetres();
    Districts maps;
    landUse(maps);
    auto v = reference("olden");
    Terrain field;
    field.load({&v.map, 1}, 1);
    Villages town;
    ready(field, town);
    evidence(town, maps[1], 120);
    envelopes(field, town);
    data.resize(town.roofs.size());
    cameraCheck(town, v.scene.camera, v.extent, argc > 1);
    for (int i = 0; i < 384; ++i) {
        Camera c{
            {5360. + 300. * std::cos(i), 3960. + 600. * std::sin(i), 245. + 200 * std::cos(i * .1)},
            orientation(rad(i * 5.), rad((i % 150) - 95.), rad(i * 17.)),
            rad((i % 72) + 31.)};
        c.offsetX = .001;
        c.offsetY = -.002;
        cameraCheck(town, c, {1920, 1080}, false);
    }
    if (argc > 1) {
        bench(town, v);
    }
    // Verify origin translation at atlas-sized coordinates without loading another terrain.
    auto first = town.roofs.front();
    V3 shift{87023.623, 17395.875, 0};
    field.origin += shift;
    town.place(field);
    require(length(town.roofs.front().anchor - (first.anchor + shift)) < 1e-7, "Atlas shift");
    v.scene.camera.eye += shift;
    cameraCheck(town, v.scene.camera, v.extent, false);
    field.surveyPath = "isolated";
    town.place(field);
    require(town.roofs.empty(), "Leaked buildings into independent survey");
    field.surveyPath.clear();
    field.regions.set(0, 0, Region::dunes);
    town.place(field);
    require(town.roofs.empty(), "Leaked buildings into wild desert region");
    // Verify fjord (Geiranger) generates procedural civilization with valid footing & envelopes.
    {
        Terrain fjordField;
        fjordField.loadFjord();
        Villages fjordTown;
        ready(fjordField, fjordTown);
        evidence(fjordTown, maps[0], 0);
        require(fjordTown.roofs.size() >= 400, "Expected rich procedural fjord civilization");
        envelopes(fjordField, fjordTown);
        if (argc > 1) {
            for (const auto &r : fjordTown.roofs) {
                if ((r.finish & 15u) == 4u) {
                    printf("fjord boat example: %.1f %.1f %.1f\n", r.anchor.x, r.anchor.y,
                           r.anchor.z);
                    break;
                }
            }
        }
    }
    // Verify Skye and Tundra generate region-styled settlements (style 1 and 2).
    for (auto [path, expectedStyle] :
         {std::pair{"assets/skye.efh", 1u}, std::pair{"assets/tundra.efh", 2u}}) {
        Terrain regField;
        const char *p = path;
        regField.load({&p, 1}, 1);
        Villages regTown;
        ready(regField, regTown);
        require(regTown.roofs.size() >= 40, "Expected regional settlements");
        envelopes(regField, regTown);
        for (const auto &r : regTown.roofs) {
            require(((r.finish >> 4) & 7u) == expectedStyle, "Regional style tag mismatch");
        }
        if (argc > 1 && !regTown.roofs.empty()) {
            const auto &r = regTown.roofs[regTown.roofs.size() / 2];
            printf("%s example: %.1f %.1f %.1f (count=%zu)\n", path, r.anchor.x, r.anchor.y,
                   r.anchor.z, regTown.roofs.size());
        }
    }
    puts("Village reprojection and placement passed");
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
