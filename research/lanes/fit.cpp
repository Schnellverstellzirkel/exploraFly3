// Fit the longitudinal deck profile in 1 m DOM observations, in the surveyed
// reference frame of each NVDB bridge. Adapted from ©Kartverket and Statens
// vegvesen, see research/lanes/README.md for sources, licences and limits.
#include "terrain.hpp"
#include "../../tools/survey-input.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
struct Route {
    Point a, b;
    double width;
};

struct Sample {
    V3 basis;
    double height;
    int fold;
};

V3 fit(const std::vector<Sample> &values, int heldOut) {
    V3 coeff{};
    for (int pass = 0; pass < 10; ++pass) {
        V3 a{}, b{}, c{}, rhs{};
        for (auto s : values) {
            if (s.fold == heldOut) {
                continue;
            }
            double error = std::abs(s.height - dot(coeff, s.basis));
            double weight = pass ? std::min(1., .08 / std::max(.0001, error)) : 1.;
            V3 v = s.basis * weight;
            a += v * s.basis.x;
            b += v * s.basis.y;
            c += v * s.basis.z;
            rhs += v * s.height;
        }
        double det = dot(a, cross(b, c));
        if (det < 1.e-6) {
            throw std::runtime_error("Insufficient deck information");
        }
        coeff = V3{dot(rhs, cross(b, c)), dot(rhs, cross(c, a)), dot(rhs, cross(a, b))} / det;
    }
    return coeff;
}

// The newer terrain is fused with a water datum correction. Measure this
// on the same aligned 10 m samples as the game before shifting the deck.
double datum(const Terrain &terrain, Point p) {
    int u = int(p.x / 10), v = int(p.y / 10);
    double shift = 0.;
    source::tile<float>(".cache/geology/olNE.tif", 2048, 128, u, 2046 - v, u + 2, 2048 - v,
                        [&](int i, int j, const float *row, int count) {
                            for (int k = 0; k < count; k++) {
                                double x = (i + k) * 10, y = (2047 - j) * 10;
                                if (row[k] < 1.) {
                                    throw std::runtime_error("Missing native DTM");
                                }
                                // The water-plane reference is zero. Surveyed
                                // DOM includes its surface, while a submerged
                                // terrain vertex lies on the inferred bed.
                                shift += (terrain.ground({x, y, 0.}) - row[k]) *
                                         (1. - std::abs(p.x - x) * .1) *
                                         (1. - std::abs(p.y - y) * .1);
                            }
                        });
    if (std::abs(shift + 34.05) > 2.) {
        throw std::runtime_error("Uncertain terrain datum");
    }
    return shift;
}

// Find the active asphalt link crossing an approach cross-section.
std::pair<double, double> approach(const std::vector<Route> &roads, Point p, V3 dir) {
    V3 side = cross(zenith, dir);
    double nearest = 8., width = 0.;
    for (auto road : roads) {
        V3 v = road.b - road.a;
        double dx = dot(v, dir);
        if (std::abs(dx) < .80 * length(v)) {
            continue;
        }
        double t = dot(p - road.a, dir) / dx;
        if (t < 0 || t > 1) {
            continue;
        }
        double offset = dot(road.a - p + v * t, side);
        if (std::abs(offset) < std::abs(nearest)) {
            nearest = offset;
            width = road.width;
        }
    }
    if (!width) {
        throw std::runtime_error("No road approach found");
    }
    return {nearest, width};
}

void process(const source::Canopy &lidar, const Terrain &terrain, const std::vector<Route> &roads,
             int id, Point a, Point b, double lengthMetres, double span, double width, int steel) {
    Point mid = a + (b - a) * .5;
    V3 dir = unit(b - a), side = cross(zenith, dir);
    std::vector<Sample> samples;
    for (int i = int(mid.x) - 40; i < int(mid.x) + 40; i++) {
        for (int j = int(mid.y) - 40; j < int(mid.y) + 40; j++) {
            V3 q = Point{i + .5, j + .5, 0} - mid;
            double t = 2. * dot(q, dir) / lengthMetres;
            if (std::abs(t) > 1. || std::abs(dot(q, side)) > .26 * width) {
                continue;
            }
            size_t k = (i - 2800) + (j - 1000) * source::N;
            samples.push_back(
                {{1., t, t * t}, lidar.ground.at(k) + lidar.cover.at(k), (i + 2 * j) % 5});
        }
    }
    V3 curve = fit(samples, -1);
    double mae = 0., rms = 0.;
    for (int k = 0; k < 5; k++) {
        auto check = fit(samples, k);
        for (auto s : samples) {
            if (s.fold != k) {
                continue;
            }
            double error = dot(s.basis, check) - s.height;
            mae += std::abs(error);
            rms += error * error;
        }
    }
    rms = std::sqrt(rms / samples.size());
    mae /= samples.size();
    double shift = datum(terrain, mid);
    if (!(mae < .3 && rms < .45 && std::abs(curve.y) * 2. < .1 * lengthMetres)) {
        throw std::runtime_error("Deck profile outside confidence envelope");
    }
    std::fprintf(stderr, "VT60 %d, %zu samples, CV MAE %.3f RMS %.3f m, datum %.3f m\n", id,
                 samples.size(), mae, rms, shift);
    curve.x += shift;
    std::printf("    // NVDB VT60 %d\n", id);
    std::printf("    {{%.4f, %.4f, %.4f}, {%.8f, %.8f, 0}, %.4f, %.4f,\n", mid.x, mid.y, curve.x,
                dir.x, dir.y, curve.y, curve.z);
    std::printf("     %.3f, %.3f, %.3f, %s, {", lengthMetres, span, width,
                steel ? "true" : "false");
    for (double sign : {-1., 1.}) {
        for (double dist : {10., 20.}) {
            auto [offset, w] =
                approach(roads, mid + dir * (sign * (.5 * lengthMetres + dist)), dir);
            std::printf("{%.4f, %.2f}", offset, w);
            if (sign < 0 || dist == 10.) {
                std::printf(", ");
            }
        }
    }
    std::printf("}},\n");
}
} // namespace

int main() try {
    TIFFSetWarningHandler(nullptr);
    source::Canopy lidar;
    Terrain field;
    const char *path = "assets/olden.efh";
    field.load({&path, 1}, 1);
    std::vector<Route> roads;
    std::ifstream lanes(".cache/lanes/olden-metric.tsv");
    Route r{};
    std::string kind;
    while (lanes >> r.a.x >> r.a.y >> r.b.x >> r.b.y >> r.width >> kind) {
        if (kind == "highway") {
            roads.push_back(r);
        }
    }
    if (!lanes.eof()) {
        throw std::runtime_error("Invalid roads");
    }
    std::ifstream stream(".cache/lanes/bridges.tsv");
    int id, steel, n = 0;
    Point a, b;
    double metres, span, width;
    std::printf(
        "// Generated by research/lanes/fit.cpp. Data credit in research/lanes/README.md.\n");
    while (stream >> id >> a.x >> a.y >> b.x >> b.y >> metres >> span >> width >> steel) {
        process(lidar, field, roads, id, a, b, metres, span, width, steel);
        ++n;
    }
    if (!stream.eof() || !n) {
        throw std::runtime_error("No valid bridges");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
