#include "terrain-ray.hpp"
#include <random>
#include <cstdio>
#include <stdexcept>
using namespace fly;
using namespace fly::itinerary;

int main() {
    auto require = [](bool ok) {
        if (!ok) {
            throw std::runtime_error("Survey ray check failed");
        }
    };
    Terrain tile;
    tile.width = tile.height = 2;
    tile.values = {2048, 3648, 3648, 2048};
    double near = survey::intersect(tile, {0, 0, 49.99}, unit({1, 1, 0}));
    require(near > 6.96 && near < 6.98);
    require(survey::intersect(tile, {0, 0, 50.}, unit({1, 1, 0})) == 0.);
    require(survey::intersect(tile, {5, 5, 80}, -zenith) == 30.);
    require(survey::intersect(tile, {-2, -2, 50}, -zenith) == 50.);
    require(survey::intersect(tile, {-2, 0, 50}, east) > 7.);
    require(survey::intersect(tile, {10, 0, 150}, -zenith) == 150.);
    require(survey::contact(1, -2, 1) == 1);
    require(survey::contact(-1, 1, 2) == 2);
    require(survey::contact(0, -2, 2) == 1);

    // Non-planar grid, discontinuity-free underwater border and oblique rays.
    tile.width = tile.height = 12;
    tile.origin = {-123456.75, 789.125, 0};
    tile.values.assign(tile.width * tile.height, 1700);
    std::mt19937 rng(375);
    auto value = [&]() { return double(rng()) / rng.max(); };
    for (int y = 1; y < tile.height - 1; ++y) {
        for (int x = 1; x < tile.width - 1; ++x) {
            tile.values[y * tile.width + x] = 1700 + int(value() * 1400);
        }
    }
    double maxErr = 0.;
    int hit = 0, miss = 0, skipped = 0;
    for (int i = 0; i < 10000; ++i) {
        Point eye = tile.origin + V3{150 * value() - 20, 150 * value() - 20, .05 + 60 * value()};
        eye.z += tile.ground(eye);
        V3 ray = unit({value() - .5, value() - .5, .8 * value() - .6});
        double curve = (ray.x * ray.x + ray.y * ray.y) / (2. * 6371000.);
        auto gap = [&](double t) {
            Point p = eye + ray * t;
            return p.z + curve * t * t - tile.ground(p);
        };
        double d = survey::intersect(tile, eye, ray);
        if (d > 0.) {
            maxErr = std::max(maxErr, std::abs(gap(d)));
            ++hit;
        } else {
            ++miss;
        }
        bool found = false;
        for (int j = 1; j <= 1200; ++j) {
            double t = .1 * j;
            if (gap(t) <= 0.) {
                require(d > 0. && d <= t + 1.e-7);
                found = true;
                break;
            }
        }
        skipped += !found && d > 0 && d < 120.;
    }
    printf("hits %d, miss %d, skipped by 0.1 m stepping %d, largest residual %.3g m\n", hit, miss,
           skipped, maxErr);
    require(maxErr < 1.e-8);
}
