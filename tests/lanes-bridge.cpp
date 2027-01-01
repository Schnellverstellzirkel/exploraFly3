#include "lanes_bridge.hpp"
#include "lanes_profiles.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace fly;

namespace {
void require(bool condition, const char *error) {
    if (!condition) {
        throw std::runtime_error(error);
    }
}

void verify(const Terrain &field, const village::Structure &site,
            const lanes::profile::Span *crossing) {
    bool slab = crossing && !crossing->steel;
    auto block = site.deck;
    require(std::isfinite(block.angle) && block.halfLength > (slab ? 2.5 : 4.) &&
                block.halfLength < 31.875 && block.halfWidth > 1.5 && block.halfWidth < 31.875 &&
                block.thickness > 0. && block.thickness < 15.94 && std::abs(block.centre.z) < 1.,
            "Span shadow envelope");
    if (crossing) {
        double lift = site.origin.z - crossing->centre.z;
        require(lift >= 0. && lift < .7, "Excessive deck displacement");
        std::printf("Short span lift %.3f m. ", lift);
    }
    require(site.vertices.size() >= 4 && site.vertices.size() < 65536, "Invalid span vertex count");
    require(site.indices.size() % 3 == 0 && !site.indices.empty(), "Invalid span triangles");
    double low = 1e9, high = -1e9;
    for (auto &v : site.vertices) {
        auto p = v.position;
        require(std::abs(p.x) < 64. && std::abs(p.y) < 64. && std::abs(p.z) < 512.,
                "Position bounds");
        require(std::abs(norm2(v.normal) - 1.) < 2e-7, "Invalid normal");
        require(v.material <= village::Surface::wood, "Invalid material");
        for (double c : {v.linear.x, v.linear.y, v.linear.z, v.occlusion}) {
            require(c > 0. && c <= 1., "Invalid pigment");
        }
        auto q = site.origin + p;
        double gap = q.z - field.elevation(q.x, q.y);
        low = std::min(low, gap);
        high = std::max(high, gap);
    }
    require(low < -.9 && high > (slab ? 1. : 1.5), "Span support mismatch");
    double surface = 0.;
    size_t deckChecks = 0;
    for (size_t i = 0; i < site.indices.size(); i += 3) {
        auto a = site.vertices.at(site.indices[i]), b = site.vertices.at(site.indices[i + 1]),
             c = site.vertices.at(site.indices[i + 2]);
        auto n = cross(b.position - a.position, c.position - a.position);
        require(length(n) > 1.e-6 && dot(unit(n), a.normal) > .99999, "Triangle normal or winding");
        require(dot(a.normal, b.normal) > .99999 && dot(a.normal, c.normal) > .99999 &&
                    a.material == b.material && a.material == c.material,
                "Face normal or material differs");
        if (a.material == village::Surface::asphalt && a.normal.z > 0.) {
            require(a.normal.z > .92, "Unphysical approach grade");
            surface += .5 * n.z;
            if (crossing) {
                V3 axis{std::cos(block.angle), std::sin(block.angle), 0.};
                for (auto v : {a, b, c}) {
                    if (std::abs(dot(v.position, axis)) > block.halfLength + 1.e-5) {
                        continue;
                    }
                    Point p = site.origin + v.position;
                    double ground = erosion::ground(field, p.x, p.y, {},
                                                    double(patchSide) / patchCells).height;
                    double maxGap = crossing->spacing < 10. ? 2.8 : 1.;
                    require(p.z > ground + .025 && p.z < ground + maxGap, "Deck clearance");
                    deckChecks++;
                }
            }
        }
    }
    if (crossing) {
        require(deckChecks >= 12, "Unverified deck");
        require(slab ? (block.thickness > .25 && block.thickness < .5)
                     : block.thickness == .87,
                "Deck construction");
    }
    double minArea = crossing && crossing->spacing < 10. ? 78. : 110.;
    require(surface > minArea && surface < 560., "Roadway or approaches absent");
    std::printf("Span %.1f %.1f, %zu vertices %zu triangles %zu GPU bytes, %.2f ≤ ground gap ≤ "
                "%.2f m, road %.1f m²\n",
                site.origin.x, site.origin.y, site.vertices.size(), site.indices.size() / 3,
                16 * site.vertices.size() + 2 * site.indices.size(), low, high, surface);
}

void connector(const std::vector<village::Structure> &sites) {
    // At the two adjacent Briksdal spans the visible surfaces need
    // identical seam vertices on both edges of the asphalt and markings.
    std::vector<Point> matched;
    for (auto v : sites[6].vertices) {
        if (v.material != village::Surface::asphalt) {
            continue;
        }
        Point a = sites[6].origin + v.position;
        for (auto w : sites[7].vertices) {
            Point b = sites[7].origin + w.position;
            if (w.material == v.material && length(a - b) < 1.e-5) {
                if (std::none_of(matched.begin(), matched.end(),
                                 [&](Point p) { return length(p - a) < 1.e-5; })) {
                    matched.push_back(a);
                }
                break;
            }
        }
    }
    require(matched.size() == 6, "Separated road link between adjacent spans");
}
} // namespace

int main() try {
    const char *path = "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    auto sites = lanes::bridges(field);
    constexpr size_t beams = std::size(lanes::profile::spans);
    require(sites.size() == 8, "Missing measured spans");
    for (size_t i = 0; i < sites.size(); i++) {
        verify(field, sites[i], i < beams ? nullptr : lanes::profile::crossings + i - beams);
    }
    connector(sites);
    auto start = std::chrono::steady_clock::now();
    uint64_t count = 0;
    for (int repeat = 0; repeat < 256; repeat++) {
        for (auto &site : lanes::bridges(field)) {
            count += site.indices.size();
        }
    }
    double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("Startup mesh generation mean %.4f ms (%lu checked indices)\n", ms / 256, count);
    V3 shift{1.7e8, -1.7e8, 0};
    field.origin += shift;
    auto moved = lanes::bridges(field);
    for (size_t i = 0; i < sites.size(); i++) {
        require(length(moved[i].origin - sites[i].origin - shift) < 1.e-6, "Origin drift");
        require(moved[i].indices == sites[i].indices, "Index drift");
        for (size_t j = 0; j < sites[i].vertices.size(); j++) {
            require(length(sites[i].vertices[j].position - moved[i].vertices[j].position) < 1.e-6,
                    "Local position drift");
        }
    }
    field.regions.set(0, 0, Region::fjord);
    require(lanes::bridges(field).empty(), "Bridges in unrelated region");
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
