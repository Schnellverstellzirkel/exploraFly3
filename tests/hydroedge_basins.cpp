// Export production water identification runs before their 5x5 display filter.
#include "resident_runs.hpp"
#include <cstdio>
#include <stdexcept>
#include <string_view>
using namespace fly;

namespace {
void checkTerraces() {
    // Both scalar tails and complete SIMD rows. The alternating columns
    // differ by one height quantum, within the accepted flood tolerance.
    for (int w : {29, 32, 63, 64, 65}) {
        Terrain field;
        field.width = w;
        field.height = 24;
        field.values.resize(w * field.height);
        auto cell = [&](int x, int y) -> uint16_t & { return field.values[y * w + x]; };
        for (int y = 0; y < field.height; ++y) {
            for (int x = 0; x < w; ++x) {
                cell(x, y) = 4000 + (x & 1);
            }
        }
        // A flat cross with two vertical neighbours on each side starts
        // a flood, yet no locally level square supports the water surface.
        cell(3, 5) = cell(5, 5) = cell(4, 5);
        resident::Runs runs;
        std::vector<Lake> bodies;
        runs.find(field, bodies);
        if (!runs.spans.empty() || !bodies.empty()) {
            throw std::runtime_error("Terrace was classified as standing water");
        }
        // A level patch at the opposite edge must qualify the original
        // component even though the seed itself is still just a cross.
        for (int y = field.height - 3; y < field.height; ++y) {
            for (int x = w - 3; x < w; ++x) {
                cell(x, y) = 4002;
            }
        }
        runs.find(field, bodies);
        if (bodies.size() != 1 || bodies[0].cells != w * field.height) {
            throw std::runtime_error("Level lake core was missed at the grid edge");
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--selftest") {
        checkTerraces();
        return 0;
    }
    if (argc != 3 && argc != 4) {
        throw std::invalid_argument("Expected --selftest | FILE.efh RUNS.tsv [GRID.r16]");
    }
    Terrain field;
    field.load({&argv[1], 1}, 1);
    if (argc == 4) {
        auto raw = std::fopen(argv[3], "wb");
        if (!raw) {
            throw std::runtime_error("Cannot write decoded terrain");
        }
        size_t n = std::fwrite(field.values.data(), sizeof(uint16_t), field.values.size(), raw);
        if (std::fclose(raw) || n != field.values.size()) {
            throw std::runtime_error("Incomplete terrain export");
        }
    }
    resident::Runs runs;
    std::vector<Lake> bodies;
    runs.find(field, bodies);
    auto stream = std::fopen(argv[2], "w");
    if (!stream) {
        throw std::runtime_error("Cannot write basin file");
    }
    int id = 0;
    size_t index = 0;
    for (auto &body : bodies) {
        ++id;
        int n = 0;
        while (n < body.cells) {
            auto [row, left, right] = runs.spans.at(index++);
            n += right - left;
            std::fprintf(stream, "%d %d %d %d %.4f\n", id, row, left, right, body.centre.z);
        }
        if (n != body.cells) {
            throw std::runtime_error("Basin extent mismatch");
        }
    }
    if (index != runs.spans.size() || std::fclose(stream)) {
        throw std::runtime_error("Run count or output error");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
