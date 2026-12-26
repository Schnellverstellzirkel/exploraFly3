#include "wateroptics.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;
using namespace fly::water;

int main(int argc, char **argv) {
    OpticsTable table;
    auto t = std::chrono::steady_clock::now();
    table.build();
    double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    using O = OpticsTable;
    auto at = [&](int page, int row, int x) {
        const auto *v =
            table.samples.data() + 4 * ((page * O::loads * O::families + row) * O::depths + x);
        return F4{v[0], v[1], v[2], v[3]};
    };
    constexpr double normal = .5625 * O::substrate / (1. - 1.7 * O::substrate / pi);
    for (int row = 0; row < O::loads * O::families; ++row) {
        V3 white = at(0, row, 0).xyz();
        V3 red = at(1, row, 0).xyz(), blue = at(2, row, 0).xyz();
        if (length(white - V3{normal, normal, normal}) > .0001 ||
            length(red - east * normal) > .0001 || length(blue - zenith * normal) > .0001) {
            return 1;
        }
        V3 deep = at(0, row, O::depths - 1).xyz();
        auto derivative = [&](int x) {
            return V3{at(0, row, x).w, at(1, row, x).w, at(2, row, x).w};
        };
        if (length(derivative(O::depths - 1)) > 1e-6) {
            return 2;
        }
        if (row % O::loads == 0 || row % O::loads == O::loads - 1) {
            std::printf("Medium %d, load %d, deep response %.5f %.5f %.5f\n", row / O::loads,
                        row % O::loads, deep.x, deep.y, deep.z);
        }
        for (int x = 0; x < O::depths; ++x) {
            F4 w = at(0, row, x);
            V3 bed = derivative(x);
            if (!(dot(w.xyz(), {.2126, .7152, .0722}) > 0)) {
                return 3;
            }
            if (std::max({std::abs(bed.x), std::abs(bed.y), std::abs(bed.z)}) > 1. ||
                dot(bed, {.2126, .7152, .0722}) < -1e-5) {
                return 4;
            }
        }
    }
    for (auto h : table.samples) {
        if (!std::isfinite(float(h))) {
            return 5;
        }
    }
    std::printf("Water optics, %zu bytes, %.3f ms startup\n", sizeof table, ms);
    if (argc > 1) {
        auto f = std::fopen(argv[1], "wb");
        if (!f) {
            return 6;
        }
        std::size_t written =
            std::fwrite(table.samples.data(), sizeof(_Float16), table.samples.size(), f);
        if (std::fclose(f) || written != table.samples.size()) {
            return 7;
        }
    }
}
