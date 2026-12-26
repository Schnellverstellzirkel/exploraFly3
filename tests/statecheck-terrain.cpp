// Difference between game ground queries and the renderer's finest terrain triangles.
#include "../research/statecheck/terrain.hpp"
#include "contact.surface.hpp"
#include <array>
#include <cstdio>
#include <random>
#include <stdexcept>
using namespace fly;

namespace {
constexpr int n = patchCells / patchSide;
constexpr double scale = 1. / (4 * 16 * n * n);

struct Stats {
    int count{}, positive{}, negative{};
    int peakId{};
    int high{}, low{};
    double second{};
    std::vector<unsigned> histogram = std::vector<unsigned>(2 * 65536);

    void add(int i, int delta) {
        if (delta > high) {
            high = delta;
            peakId = i;
        }
        low = std::min(low, delta);
        ++histogram[std::abs(delta)];
        positive += delta * scale > .25;
        negative += delta * scale < -.25;
        second += double(delta) * delta;
        ++count;
    }

    double percentile(double p) const {
        unsigned accumulated = 0;
        for (unsigned i = 0; i < histogram.size(); ++i) {
            accumulated += histogram[i];
            if (accumulated >= p * count) {
                return i * scale;
            }
        }
        throw std::runtime_error("quantile overrun");
    }

    void report(const Terrain &f) const {
        std::printf(
            "  %d land cells, area RMS %.6f m, peak absolute p95/99/99.9 %.5f/%.5f/%.5f m\n", count,
            4 * scale * std::sqrt(second / (90 * std::max(count, 1))), percentile(.95),
            percentile(.99), percentile(.999));
        std::printf("  signed extrema %+.5f / %+.5f m, %d above +25 cm and %d below -25 cm\n",
                    low * scale, high * scale, positive, negative);
        if (high > 0) {
            auto p = f.origin + V3{(peakId % f.width + .5 / n) * gridStep,
                                   (peakId / f.width + .5 / n) * gridStep, 0};
            double ground = f.elevation(p.x, p.y), mesh = statecheck::meshHeight(f, p.x, p.y);
            std::printf("  highest excess at %.2f %.2f, CPU %.5f vs triangle %.5f m\n", p.x, p.y,
                        ground, mesh);
            if (std::abs(mesh - ground - high * scale) > 1e-8) {
                throw std::runtime_error("saddle peak");
            }
        }
    }
};

// Evaluate actual vertex samples and triangle barycentrics, independently
// of the algebraic mixed-term correction used by meshHeight.
void points(const Terrain &f) {
    std::mt19937_64 rng(711284);
    double worst = 0., contactError = 0.;
    const double s = gridStep / n;
    for (int k = 0; k < 131072; ++k) {
        int i = int(rng() % ((f.width - 2) * n));
        int j = int(rng() % ((f.height - 2) * n));
        double x = f.origin.x + i * s, y = f.origin.y + j * s;
        double u = double(rng() >> 11) * 0x1p-53, v = double(rng() >> 11) * 0x1p-53;
        double h00 = f.elevation(x, y), h11 = f.elevation(x + s, y + s);
        double h10 = f.elevation(x + s, y), h01 = f.elevation(x, y + s);
        double ref = u > v ? (1. - u) * h00 + (u - v) * h10 + v * h11
                           : (1. - v) * h00 + (v - u) * h01 + u * h11;
        Point sample{x + s * u, y + s * v, 0.};
        double query = statecheck::meshHeight(f, sample.x, sample.y);
        double collision = contact::ground(f, sample);
        if (!std::isfinite(query) || !std::isfinite(collision)) {
            throw std::runtime_error("nonfinite terrain query");
        }
        contactError = std::max(contactError, std::abs(collision - std::max(0., ref)));
        worst = std::max(worst, std::abs(query - ref));
    }
    std::printf("  correction and contact vs 131072 barycentric samples %.6g / %.6g m\n", worst,
                contactError);
    if (worst > 1e-8 || contactError > 1e-8) {
        throw std::runtime_error("mesh reconstruction");
    }
}

void audit(const char *path) {
    std::printf("%s\n", path);
    Terrain f;
    f.load({&path, 1}, 1);
    Stats stats;
    int coast = 0, edge = 0;
    for (int y = 0; y < f.height; ++y) {
        for (int x = 0; x < f.width; ++x) {
            int id = y * f.width + x;
            const auto *a = f.values.data() + id;
            if (!y || !x || y + 1 == f.height || x + 1 == f.width) {
                edge += altitude(*a) != -112.;
            }
            if (y + 1 == f.height || x + 1 == f.width) {
                continue;
            }
            int b = a[1], c = a[f.width], d = a[f.width + 1];
            if (std::min({int(*a), b, c, d}) <= 2048) {
                coast += std::max({int(*a), b, c, d}) > 2048;
                continue;
            }
            stats.add(id, *a + d - b - c);
        }
    }
    std::printf(
        "  %d shoreline cells excluded, %d edge heights differing from open-ocean sentinel\n",
        coast, edge);
    stats.report(f);
    points(f);
}
} // namespace

int main(int argc, char **argv) try {
    for (int i = 1; i < argc; ++i) {
        audit(argv[i]);
    }
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "Terrain state check failed: %s\n", e.what());
    return 1;
}
