#include "resident_heights.hpp"
#include "terrain.hpp"
#include <stdexcept>
#include <fstream>
#include <zstd.h>

namespace fly {
namespace {
std::vector<uint32_t> readPages(const std::string &file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    auto n = in.tellg();
    if (n <= 0 || n > 32 * 1024 * 1024) {
        throw std::runtime_error("Missing or invalid " + file);
    }
    std::vector<char> packed(static_cast<size_t>(n));
    if (!in.seekg(0).read(packed.data(), n)) {
        throw std::runtime_error("Short " + file);
    }
    auto size = ZSTD_getFrameContentSize(packed.data(), packed.size());
    constexpr unsigned pageBytes = (Grades::block + 1) * 4;
    if (!size || size % pageBytes || size > 65535 * pageBytes) {
        throw std::runtime_error("Invalid terrain page size in " + file);
    }
    std::vector<uint32_t> data(size / 4);
    if (ZSTD_decompress(data.data(), size, packed.data(), packed.size()) != size) {
        throw std::runtime_error("Corrupt " + file);
    }
    return data;
}
} // namespace

void Grades::read(std::string_view path, unsigned x, unsigned y, Heights &ground, int pitch) {
    if (path != "assets/olden.efh" && path != "assets/fjord.efh") {
        return;
    }
    auto base = std::string(path.substr(0, path.size() - 4));
    auto roads = readPages(base + ".grade.zst");
    auto rocks = readPages(base + ".crag.zst");
    unsigned first = roads.size() / (block + 1), pages = first + rocks.size() / (block + 1);
    if (pages > 65535) {
        throw std::runtime_error("Too many terrain pages");
    }
    unsigned start = words.empty() ? header : words.size();
    words.resize(start + directory + pages * block);
    words[y * 4 + x] = start;
    transport[y * 4 + x] = uint16_t(first);
    for (unsigned p = 0; p < pages; ++p) {
        // Earthworks can move the 10 m control points. Survey detail is
        // encoded relative to those controls and may only change the blend.
        bool crag = p >= first;
        auto src = crag ? rocks.data() + (p - first) * (block + 1) : roads.data() + p * (block + 1);
        unsigned key = *src++;
        if (key >= 2 * directory || ((words[start + key / 2] >> ((key & 1) * 16)) & 65535)) {
            throw std::runtime_error("Invalid or overlapping terrain pages");
        }
        words[start + key / 2] |= (p + 1) << ((key & 1) * 16);
        auto dst = words.data() + start + directory + p * block;
        std::copy_n(src, block, dst);
        for (unsigned j = 0; j < 4; ++j) {
            for (unsigned i = 0; i < 4; ++i) {
                uint32_t &a = dst[32 * j + 2 * i];
                unsigned code = a & 65535;
                if (crag && code > 15) {
                    throw std::runtime_error("Survey moved a terrain anchor");
                }
                if (!code || crag) {
                    continue;
                }
                unsigned u = x * gridSide + 4 * (key % 1024) + i,
                         v = y * gridSide + 4 * (key / 1024) + j;
                auto &z = ground[v * pitch + u];
                if (code <= 2051 || std::abs(int(code) - int(z)) > 128) {
                    throw std::runtime_error("Invalid earthworks height");
                }
                z = uint16_t(code);
                a = (a & 0xffff0000u) | 15u;
            }
        }
    }
}

void Terrain::load(std::span<const char *const> paths, int columns, Point southwestCentre) {
    // Decode the entire atlas before publishing any layout changes.
    // A reused Terrain may replace a previously populated tile with sea.
    values = resident::loadAtlas(paths, columns);
    regions = {};
    grades.words.clear();
    grades.transport.fill(0);
    for (unsigned i = 0; i < paths.size(); ++i) {
        if (paths[i]) {
            grades.read(paths[i], i % columns, i / columns, values, columns * gridSide);
        }
        regions.set(i % columns, i / columns, paths[i] ? regionOf(paths[i]) : Region::sea);
    }
    width = columns * gridSide;
    height = int(paths.size() / columns) * gridSide;
    origin = southwestCentre - V3{regionWidth / 2, regionWidth / 2, 0};
    surveyPath.clear();
}

void Terrain::loadSurvey(const char *heightPath, Point centre) {
    if (!heightPath || !std::string_view(heightPath).ends_with(".efh") ||
        regionOf(heightPath) != Region::fjord) {
        throw std::invalid_argument("Expected an alternate fjord survey .efh path");
    }
    std::string cover = heightPath;
    cover.replace(cover.size() - 3, 3, "veg");
    load({&heightPath, 1}, 1, centre);
    surveyPath = std::move(cover);
}

void Terrain::loadFjord() {
    const char *paths[]{"assets/fjord.efh"};
    load(paths, 1);
}

double Terrain::elevation(double x, double y) const {
    double u = (x - origin.x) / gridStep, v = (y - origin.y) / gridStep;
    if (!(u >= 0 && v >= 0 && u < width - 1 && v < height - 1)) {
        return -112;
    }
    int i = int(u), j = int(v);
    auto a = values.data() + j * width + i;
    auto row = [&](int p) { return altitude(a[p]) + double(a[p + 1] - a[p]) * (u - i) / 16; };
    double lo = row(0);
    return lo + (row(width) - lo) * (v - j);
}

V3 Terrain::gradient(double x, double y, double radius) const {
    return V3{elevation(x + radius, y) - elevation(x - radius, y),
              elevation(x, y + radius) - elevation(x, y - radius), 0} /
           (2 * radius);
}

GridFrame relativeGrid(const Terrain &terrain, Point eye) {
    V3 grid = (eye - terrain.origin) / gridStep;
    double u = std::round(grid.x), v = std::round(grid.y);
    return {{float(u), float(v), 1.f / terrain.width, 1.f / terrain.height},
            pack({(grid.x - u) * gridStep, (grid.y - v) * gridStep, eye.z}, gridStep)};
}
} // namespace fly
