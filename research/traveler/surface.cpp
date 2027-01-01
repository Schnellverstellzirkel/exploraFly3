#include "airfield_survey.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>
#include <stdexcept>
#include <vector>
#include "roadway.hpp"
#include "read_pack.hpp"

using namespace fly;
using Clock = std::chrono::steady_clock;

static void check(bool result, const char *detail) {
    if (!result) {
        throw std::runtime_error(detail);
    }
}

int main(int argc, char **argv) try {
    auto survey = AirfieldSurvey::load();
    auto local = survey.local(), wide = survey.wide();
    check(wide.x0 == -30720 && wide.y0 == -26480 && wide.pitch == 40 && wide.side == 1536,
          "Valley footprint");
    size_t cursor = 0;
    for (unsigned side = AirfieldSurvey::valleySide; side; side >>= 1) {
        size_t end = cursor + 4 * side * side;
        check(end <= survey.valley.size(), "Missing material level");
        unsigned maximum = 0;
        for (; cursor < end; cursor += 4) {
            auto row = survey.valley.data() + cursor;
            maximum = std::max(maximum, unsigned(row[0] + row[1] + row[2] + row[3]));
        }
        // At most one extra code from independently rounded mip averages.
        check(maximum <= (side == AirfieldSurvey::valleySide ? 255u : 256u), "Valley area");
    }
    check(cursor == survey.valley.size(), "Extra material levels");
    auto bounds = survey.nearDomain();
    RoadNetwork roads(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
    HeightMesh mesh;
    auto start = Clock::now();
    float epsilon = argc > 1 ? std::stof(argv[1]) : .075f;
    mesh.build(wide, local, 220.f, epsilon, roads.contacts());
    double time = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    printf("%zu vertices %zu triangles %.2f MiB %.2f ms build\n", mesh.vertices.size(),
           mesh.indices.size() / 3, (mesh.vertices.size() * 8 + mesh.indices.size() * 4) / 1048576.,
           time);
    std::vector<uint64_t> edges;
    edges.reserve(mesh.indices.size());
    int64_t area = 0;
    for (auto &tile : mesh.patches) {
        for (uint32_t i = tile.first; i < tile.end; i += 3) {
            for (int j = 0; j < 3; ++j) {
                uint32_t u = mesh.indices[i + j], v = mesh.indices[i + (j + 1) % 3];
                auto a = mesh.vertices.at(u), b = mesh.vertices.at(v);
                check(u != v && tile.x <= a.x && a.x <= tile.x + tile.width && tile.y <= a.y &&
                          a.y <= tile.y + tile.width && tile.low <= a.z && a.z <= tile.high,
                      "Patch bounds");
                area += int64_t(b.x) * a.y - int64_t(b.y) * a.x;
                if ((a.x == b.x && (a.x == 0 || a.x == mesh.far.width)) ||
                    (a.y == b.y && (a.y == 0 || a.y == mesh.far.width))) {
                    continue;
                }
                edges.push_back((uint64_t(std::min(u, v)) << 32) | (uint64_t(std::max(u, v)) << 1) |
                                (u > v));
            }
        }
    }
    check(area == 2LL * mesh.far.width * mesh.far.width, "Survey footprint");
    std::sort(edges.begin(), edges.end());
    check(edges.size() % 2 == 0, "Odd boundary count");
    for (size_t i = 0; i < edges.size(); i += 2) {
        check((edges[i] ^ 1) == edges[i + 1] && (i == 0 || edges[i - 1] < edges[i]),
              "Unpaired edge");
    }
    printf("%zu interior edges paired exactly twice\n", edges.size() / 2);

    double maxNear = 0, maxRunway = 0, maxGap = 0, ms = 0;
    auto &g = mesh.near;
    auto grid = [&](int i, int j) {
        double x = mesh.lattice.x + (g.x + i) * mesh.lattice.z;
        double y = mesh.lattice.y + (g.y + j) * mesh.lattice.z;
        auto at = [&](double dx, double dy) {
            double z = mesh.height(x + dx, y + dy);
            check(std::isfinite(z), "Missing contact");
            return z;
        };
        double z = at(0, 0);
        if (i == 0 || j == 0 || i == g.width || j == g.width) {
            for (double d : {-1e-5, 1e-5}) {
                maxGap = std::max({maxGap, std::abs(at(d, 0) - z), std::abs(at(0, d) - z)});
            }
        }
        double t = std::clamp(std::min(std::min(x - bounds.x, bounds.x + bounds.z - x),
                                       std::min(y - bounds.y, bounds.y + bounds.w - y)) /
                                  220.,
                              0., 1.);
        double h = std::lerp(wide.sample(x, y), local.sample(x, y), t * t * (3. - 2. * t));
        double err = std::abs(h - z);
        maxNear = std::max(maxNear, err);
        if (std::abs(x) < 24 && y >= -64 && y <= 1800) {
            maxRunway = std::max(maxRunway, err);
        }
    };
    for (int i = 0; i <= g.width; ++i) {
        grid(i, 0);
        grid(i, g.width);
        grid(0, i);
        grid(g.width, i);
    }
    std::mt19937 gen(731);
    for (int i = 0; i < 50000; ++i) {
        grid(gen() % g.width, gen() % g.width);
    }
    check(maxGap < .0002 && maxNear <= epsilon + .0001, "Mesh tolerance or seam");
    for (auto band : local.bands) {
        auto a = band.axis;
        V3 origin{a.x, a.y, 0.}, delta{a.z - a.x, a.w - a.y, 0.};
        auto normal = unit(cross(delta, zenith));
        double peak = 0.;
        int count = 0;
        for (int i = 0; i < int(length(delta)); i++) {
            for (int j = -7; j <= 7; ++j) {
                auto p = origin + i * unit(delta) + (j / 7.) * band.radius * normal;
                double diff = mesh.height(p.x, p.y) - local.sample(p.x, p.y);
                check(std::isfinite(diff), "Lost roll surface");
                peak = std::max(peak, std::abs(diff));
                ++count;
            }
        }
        check(peak <= band.tolerance + .5 * local.range / 65535.,
              "Graded surface lost contact precision");
        printf("%d swath contacts, largest difference from filtered grid %.2f mm\n", count,
               peak * 1.e3);
    }
    check(!std::isfinite(mesh.height(mesh.lattice.x - 1, 0)), "Missing edge");
    start = Clock::now();
    double total = 0;
    for (int i = 0; i < 100000; ++i) {
        total += mesh.height(std::sin(i * .1) * 1206., std::cos(i * .1) * 1209. + 500.);
    }
    ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    check(std::isfinite(total), "Contact gap");
    printf("Peak sampled residual %.5f m, strip %.5f m, seam ±10 µm difference %.3f µm, contact "
           "%.2f µs/query\n",
           maxNear, maxRunway, maxGap * 1e6, ms / 100.);
    auto cells = roads.grid();
    int occupied = 0;
    uint32_t peak = 0;
    size_t refs = 0;
    for (int i = 0; i < roads.side * roads.side; ++i) {
        uint32_t n = cells[i] & 255u, offset = cells[i] >> 8;
        peak = std::max(peak, n);
        occupied += n > 0;
        refs += n;
        for (uint32_t j = 0; j < n; ++j) {
            auto address = cells.at(offset + j);
            check((address & 0x7fffffffu) + (address >> 31 ? 9 : 10) <= cells.size(),
                  "Road grid reference");
        }
    }
    printf("Road grid %zu bytes, %d active cells, %.2f mean and %u peak references\n",
           cells.size() * 4, occupied, double(refs) / occupied, peak);
    for (auto &span : roads.decks) {
        double low = 1e6, high = -1e6, center = 0;
        for (int i = 0; i <= 200; ++i) {
            for (int sign : {-1, 1}) {
                double s = sign * span.halfLength, t = (i - 100) * span.halfWidth / 100;
                double x = span.x + span.u * s + span.v * t, y = span.y + span.v * s - span.u * t;
                double diff = mesh.height(x, y) - (span.z + s * span.grade + t * span.crossfall);
                low = std::min(low, diff);
                high = std::max(high, diff);
                if (i == 100) {
                    center = std::max(center, std::abs(diff));
                }
            }
        }
        check(low >= -.005 && high < 0., "Deck contact exceeds the 3 mm setback plus quantization");
        printf("Span %.1f m, central clearance %.3f m, contact centre error %.4f m, extremal "
               "offsets %+.4f..%+.4f m\n",
               2 * span.halfLength, span.z - mesh.height(span.x, span.y), center, low, high);
    }
    std::vector<double> curvature;
    auto height = [&](RoadPoint p) {
        double z = mesh.height(p.x, p.y);
        for (auto &deck : roads.decks) {
            z = deck.elevation(p.x, p.y, z);
        }
        return z;
    };
    for (auto &road : roads.lines) {
        double previous = 0, width = 0;
        for (size_t i = 1; i < road.nodes.size(); ++i) {
            auto a = road.nodes[i - 1], b = road.nodes[i];
            double d = std::hypot(b.x - a.x, b.y - a.y), grade = (height(b) - height(a)) / d;
            if (i > 1) {
                curvature.push_back(2 * std::abs(grade - previous) / (d + width));
            }
            width = d;
            previous = grade;
        }
    }
    std::sort(curvature.begin(), curvature.end());
    printf("Absolute station curvature per metre, p50/90/99/max");
    for (double p : {.5, .9, .99, 1.}) {
        printf(" %.5f", curvature.at(size_t(p * (curvature.size() - 1))));
    }
    puts("");
    return 0;
} catch (std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
