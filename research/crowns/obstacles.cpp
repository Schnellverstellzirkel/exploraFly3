// Check every exported crown against independently decoded obstacle data.
#include "crowns.hpp"
#include "lanes.hpp"
#include "terrain.hpp"
#include "villages_data.hpp"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <stdexcept>

int main() try {
    using namespace fly;
    auto trees = readCrowns();
    auto lanesData = lanes::read("assets/lanes.efl");
    double roadDistance = 6;
    for (auto c : trees) {
        double x = 20480 + 2800 + (c.x + .5) / 16;
        double y = 20480 + 1000 + (c.y + .5) / 16;
        double d = lanes::clearance(lanesData, int(Region::olden), x, y);
        if (!(d >= .2 - 1e-5)) {
            throw std::runtime_error("Crown centre in dry lane");
        }
        roadDistance = std::min(d, roadDistance);
    }

    std::ifstream input("assets/olden.efb", std::ios::binary);
    village::Header header;
    if (!input.read(reinterpret_cast<char *>(&header), sizeof header) ||
        header.magic != village::Header{}.magic || header.region != unsigned(Region::olden) ||
        !header.count) {
        throw std::runtime_error("Bad building survey");
    }
    double roofDistance = 1e10;
    for (size_t i = 0; i < header.count; ++i) {
        village::Roof roof;
        if (!input.read(reinterpret_cast<char *>(&roof), sizeof roof) || !roof.valid()) {
            throw std::runtime_error("Bad building");
        }
        double angle = roof.turn * std::numbers::pi / 32768;
        double cosine = std::cos(angle), sine = std::sin(angle);
        double a = roof.length / 8., b = roof.width / 8.;
        double x = roof.east / 64. - 2800, y = roof.north / 64. - 1000;
        for (auto c : trees) {
            double dx = (c.x + .5) / 16 - x, dy = (c.y + .5) / 16 - y;
            double u = dx * cosine + dy * sine, v = dy * cosine - dx * sine;
            double d =
                std::hypot(u - std::clamp(u, -a, a), v - std::clamp(v, -b, b)) - c.radius / 32.;
            if (!(d >= .25 - 1e-5)) {
                throw std::runtime_error("Crown disk on roof");
            }
            roofDistance = std::min(d, roofDistance);
        }
    }
    printf("%zu crowns, %u roofs · narrowest disk/roof gap %.5f m, centre/lane gap %.5f m\n",
           trees.size(), header.count, roofDistance, roadDistance);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
