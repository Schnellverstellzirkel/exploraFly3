// Export production water identification runs before their 5x5 display filter.
#include "resident_runs.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

int main(int argc, char **argv) try {
    if (argc != 3 && argc != 4) {
        throw std::invalid_argument("Expected FILE.efh RUNS.tsv [GRID.r16]");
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
