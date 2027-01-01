#include "crowns.hpp"
#include "contact.lakes.hpp"
#include "lanes.hpp"
#include "survey.hpp"
#include "villages.hpp"
#include "villages_land.hpp"
#include <chrono>
#include <cstdio>
#include <map>
#include <stdexcept>

namespace {
using namespace fly;
void require(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

void inspect(Region id, const char *path, const village::District &district,
             std::span<const uint32_t> lane) {
    Terrain field;
    field.load({&path, 1}, 1);
    resident::Runs runs;
    std::vector<Lake> bodies;
    runs.find(field, bodies);
    ContactLakes lakes;
    lakes.assign(field, runs.spans);
    Survey cover;
    cover.read(field);
    if (id == Region::olden) cover.observed = readCrowns();
    Villages town;
    auto t = std::chrono::steady_clock::now();
    town.layout(field, lakes, cover);
    double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    printf("%s %.2f ms, %zu roofs, %zu props, %u fields, %u trees, %u bytes\n", path, ms,
           town.roofs.size(), town.props.size(), town.access.parcels, town.access.planted,
           town.access.bytes);
    std::map<unsigned, std::vector<const Villages::Building *>> near;
    unsigned reserved = 0;
    for (auto &r : town.roofs) {
        auto p = r.anchor;
        double a = .125 * (r.dimension & 255), b = .125 * ((r.dimension >> 8) & 255);
        double radius = std::hypot(a, b) + 10.;
        if (district.land(p.x, p.y, std::hypot(a, b)) >= village::District::reserved) {
            printf("reserved %.2f %.2f\n", p.x, p.y);
            reserved++;
        }
        auto page = [](double x) { return int((20480. + x) / 128.); };
        for (int j = page(p.y - radius); j <= page(p.y + radius); j++) {
            for (int i = page(p.x - radius); i <= page(p.x + radius); i++) {
                near[unsigned(j * 320 + i)].push_back(&r);
            }
        }
    }
    for (auto &p : town.props) {
        // Snow markers and guard stones delineate the mapped road itself.
        if (p.mesh == 1 || p.mesh == 5) continue;
        require(district.land(p.anchor.x, p.anchor.y) < village::District::reserved,
                "Residential detail in reserved use");
        if (p.mesh == 3) {
            require(district.land(p.anchor.x, p.anchor.y, 3.) == village::District::agriculture,
                    "Pasture fence outside a field");
        }
    }
    for (const auto &p : cover.planted) {
        unsigned key = p.key % Survey::pages;
        double x = 128. * (key % 320) + (p.tree.x + .5) / 16. - 20480.;
        double y = 128. * (key / 320) + (p.tree.y + .5) / 16. - 20480.;
        require(district.land(x, y, p.tree.radius / 32.) < village::District::reserved,
                "Planted crown in reserved use");
    }
    size_t roots = 0, foliage = 0, close = 0;
    std::array<Crown, crownCapacity> out;
    double gap = 1e6;
    for (auto &[key, roofs] : near) {
        size_t n = fillCrowns(out, field, cover, id, key, lane, cover.observed);
        roots += n;
        for (size_t i = 0; i < n; ++i) {
            auto tree = out[i];
            double x = 128. * (key % 320) + (tree.x + .5) / 16. - 20480.;
            double y = 128. * (key / 320) + (tree.y + .5) / 16. - 20480.;
            for (auto r : roofs) {
                double dx = x - r->anchor.x, dy = y - r->anchor.y;
                double c = int16_t(r->axis) / 32767., s = int16_t(r->axis >> 16) / 32767.;
                double along = std::abs(dx * c + dy * s) - .125 * (r->dimension & 255);
                double across = std::abs(dy * c - dx * s) - .125 * ((r->dimension >> 8) & 255);
                double d = std::hypot(std::max(along, 0.), std::max(across, 0.));
                double radius = tree.radius / 32.;
                if (d >= 12.) continue;
                // Recompute distance to the true oriented eaves
                // independently of the streamer's 32 m bin representation.
                gap = std::min(gap, d - radius * .085);
                foliage += d + .004 < radius;
                ++close;
            }
        }
    }
    printf("%zu pages, %zu roots, %zu close tree-roof pairs, %zu crown overlaps, "
           "minimum flare clearance %.3f m\n",
           near.size(), roots, close, foliage, gap);
    require(!reserved, "Incompatible land use");
    require(roots > 100000 && close > 5000, "Missing canopy samples");
    require(!foliage, "Tree crown crosses a roof");
}
} // namespace

int main() try {
    using namespace fly;
    std::array<village::District, 2> districts;
    village::readDistricts(districts);
    warmCrowns();
    auto lane = lanes::read("assets/lanes.efl");
    inspect(Region::fjord, "assets/fjord.efh", districts[0], lane);
    inspect(Region::olden, "assets/olden.efh", districts[1], lane);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
