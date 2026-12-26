#include "lanes.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <zstd.h>

namespace fly {
namespace lanes {
static_assert(std::endian::native == std::endian::little);

void validate(std::span<const uint32_t> words) {
    if (words.size() < roots || words.size() % 2 || words.size_bytes() > maxBytes) {
        throw std::runtime_error("Invalid lane table size");
    }
    // Require canonical, densely packed pages and lists. No unchecked offset
    // from disk can become a storage-buffer address in the ground pass.
    size_t pages = 0;
    for (uint32_t item : words.first(roots)) {
        if (item != 0 && ((item >> 16) == 0 || (item & 65535) != pages++)) {
            throw std::runtime_error("Invalid lane page");
        }
    }
    size_t cursor = roots + 16 * pages;
    if (cursor > words.size()) {
        throw std::runtime_error("Truncated lane pages");
    }
    size_t tile = roots;
    for (uint32_t item : words.first(roots)) {
        if (!item) {
            continue;
        }
        unsigned mask = item >> 16;
        for (int k = 0; k < 16; ++k) {
            uint32_t header = words[tile++];
            uint32_t count = header & 255;
            if (((mask >> k) & 1) != (count != 0) || (count && (header >> 8) != cursor / 2)) {
                throw std::runtime_error("Invalid lane reference");
            }
            cursor += 2 * count;
        }
    }
    if (cursor != words.size()) {
        throw std::runtime_error("Invalid lane payload");
    }
    for (size_t i = tile; i < cursor; i += 2) {
        if (((words[i] >> 22) & 255) == 0 || !((words[i] ^ words[i + 1]) & 0x3fffff)) {
            throw std::runtime_error("Degenerate lane segment");
        }
    }
}

std::vector<uint32_t> read(const char *path) {
    auto close = [](FILE *f) { std::fclose(f); };
    std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
    if (!f || std::fseek(f.get(), 0, SEEK_END)) {
        throw std::runtime_error("Missing lane table");
    }
    long size = std::ftell(f.get());
    std::rewind(f.get());
    uint32_t header[2]{};
    if (size <= 8 || size_t(size) > ZSTD_compressBound(maxBytes) + 8 ||
        std::fread(header, 1, 8, f.get()) != 8 || header[0] != magic || header[1] > maxBytes / 4 ||
        header[1] < roots) {
        throw std::runtime_error("Invalid lane table header");
    }
    std::vector<uint32_t> words(header[1]);
    std::vector<uint8_t> in(size - 8);
    if (std::fread(in.data(), 1, in.size(), f.get()) != in.size() ||
        ZSTD_decompress(words.data(), words.size() * 4, in.data(), in.size()) != words.size() * 4) {
        throw std::runtime_error("Corrupt lane table");
    }
    validate(words);
    return words;
}

double clearance(std::span<const uint32_t> words, int region, double x, double y) {
    if (unsigned(region) > 1 || !(x >= 0 && x < 40960 && y >= 0 && y < 40960)) {
        return 6.;
    }
    unsigned u = unsigned(x) >> 5, v = unsigned(y) >> 5;
    uint32_t page = words[(region * rootSide + (v >> 2)) * rootSide + (u >> 2)];
    unsigned cell = (v & 3) * 4 + (u & 3);
    if (!(page & (65536u << cell))) {
        return 6.;
    }
    uint32_t header = words[roots + (page & 65535) * 16 + cell];
    auto links = words.subspan((header >> 8) * 2, (header & 255) * 2);
    // Work in the exact 1/32 m coordinate lattice until the final result.
    x = (x - 32 * u + 16) * 32;
    y = (y - 32 * v + 16) * 32;
    double gap = 6. * 32.;
    for (size_t i = 0; i < links.size(); i += 2) {
        uint32_t a = links[i], b = links[i + 1];
        if ((a & b) >> 31) {
            continue; // Kinds 6 and 7 are reserved for streams.
        }
        double ax = a & 2047, ay = (a >> 11) & 2047;
        double dx = (b & 2047) - ax, dy = ((b >> 11) & 2047) - ay;
        double rx = x - ax, ry = y - ay;
        double t = std::clamp((rx * dx + ry * dy) / (dx * dx + dy * dy), 0., 1.);
        rx -= t * dx;
        ry -= t * dy;
        gap = std::min(gap, std::sqrt(rx * rx + ry * ry) - ((a >> 22) & 255) * .8);
    }
    return gap * (1. / 32.);
}
} // namespace lanes

void loadLanes(const Gpu &gpu, Buffer &table, const Terrain &field, const char *path) {
    if (!field.surveyPath.empty()) {
        // Standalone surveys reuse the fjord climate. Give the shader a full
        // empty root so that none of the packaged island geometry can leak.
        std::vector<uint32_t> empty(lanes::roots);
        table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, empty.data(),
                     empty.size() * sizeof(uint32_t));
        return;
    }
    for (int j = 0; j < field.height / gridSide; ++j) {
        for (int i = 0; i < field.width / gridSide; ++i) {
            if (field.regions.at(i, j) <= Region::olden) {
                auto words = lanes::read(path);
                table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, words.data(),
                             words.size() * sizeof(uint32_t));
                return;
            }
        }
    }
    // No Norwegian islands in the atlas. Keep a valid descriptor.
    constexpr uint64_t zero = 0;
    table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &zero, sizeof zero);
}
} // namespace fly
