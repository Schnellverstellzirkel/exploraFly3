#pragma once
#include "villages_data.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <zstd.h>

namespace fly::village {
// Short-lived during settlement. Each nonempty run represents 8 m N50
// cells, west inclusive and east exclusive, in one Norwegian region.
struct District {
    static constexpr int side = 5120;
    enum Land : uint16_t { unclassified, agriculture, built, reserved, industry, quarry };
    struct Run {
        uint16_t row, west, east;
        Land use;
    };
    static_assert(sizeof(Run) == 8);

    std::vector<Run> runs;
    std::vector<Roof> sites; // Zero length denotes an occupied point without a fitted gable.
    std::array<uint32_t, side + 1> first{};

    void index() {
        first.fill(0);
        unsigned row = 0, right = 0;
        for (auto r : runs) {
            if (r.row >= side || r.west >= r.east || r.east > side || r.use < agriculture ||
                r.use > quarry || r.row < row || (r.row == row && r.west < right)) {
                throw std::runtime_error("Invalid settlement land use");
            }
            row = r.row;
            right = r.east;
            ++first[row + 1];
        }
        for (int j = 0; j < side; ++j) {
            first[j + 1] += first[j];
        }
        for (auto r : sites) {
            constexpr int32_t limit = 20480 * 64;
            if (r.length ? !r.valid()
                         : r.width || r.eave || r.rise || r.turn || r.use > Use::boat ||
                               r.east < -limit || r.north < -limit || r.east >= limit ||
                               r.north >= limit) {
                throw std::runtime_error("Invalid settlement site");
            }
        }
    }

    // Highest priority use intersecting a conservative footprint.
    Land land(double x, double y, double radius = 0.) const {
        auto cell = [](double z) { return std::clamp(int((z + 20480.) * .125), 0, side - 1); };
        int west = cell(x - radius), east = cell(x + radius);
        int south = cell(y - radius), north = cell(y + radius);
        Land found = unclassified;
        for (int j = south; j <= north; ++j) {
            for (auto k = first[j]; k < first[j + 1]; ++k) {
                auto r = runs[k];
                if (r.west > east) break;
                if (r.east > west) found = std::max(found, r.use);
            }
        }
        return found;
    }
};

inline void readDistricts(std::array<District, 2> &dest, const char *path = "assets/holdings.efz") {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto n = file.tellg();
    if (n <= 0 || n > 2 * 1024 * 1024) {
        throw std::runtime_error(std::string("Missing or invalid ") + path);
    }
    std::vector<char> packed(static_cast<size_t>(n));
    if (!file.seekg(0).read(packed.data(), n)) {
        throw std::runtime_error("Truncated settlement survey");
    }
    auto size = ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (size < 20 || size > 4 * 1024 * 1024) {
        throw std::runtime_error("Invalid settlement survey size");
    }
    std::vector<char> raw(size);
    if (ZSTD_decompress(raw.data(), size, packed.data(), packed.size()) != size ||
        std::memcmp(raw.data(), "EFZ1", 4)) {
        throw std::runtime_error("Corrupted settlement survey");
    }
    uint32_t counts[4];
    std::memcpy(counts, raw.data() + 4, sizeof counts);
    std::span<const char> src = std::span(raw).subspan(20);
    auto read = [&](auto &v, size_t count) {
        size_t bytes = count * sizeof(v[0]);
        if (!count || bytes > src.size()) {
            throw std::runtime_error("Short settlement table");
        }
        v.resize(count);
        std::memcpy(v.data(), src.data(), bytes);
        src = src.subspan(bytes);
    };
    for (unsigned i = 0; i < dest.size(); ++i) {
        auto &district = dest[i];
        read(district.runs, counts[2 * i]);
        read(district.sites, counts[2 * i + 1]);
        district.index();
    }
    if (!src.empty()) {
        throw std::runtime_error("Trailing settlement records");
    }
}
} // namespace fly::village
