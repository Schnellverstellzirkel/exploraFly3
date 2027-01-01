#include "resident_heights.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <stdexcept>
#include <fstream>
#include <zstd.h>

namespace fly {
namespace {
std::vector<uint32_t> readPages(const std::string &file, bool bands = false) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    auto n = in.tellg();
    if (n <= 0 || n > (bands ? 54 : 32) * 1024 * 1024) {
        throw std::runtime_error("Missing or invalid " + file);
    }
    std::vector<char> packed(static_cast<size_t>(n));
    if (!in.seekg(0).read(packed.data(), n)) {
        throw std::runtime_error("Short " + file);
    }
    auto size = ZSTD_getFrameContentSize(packed.data(), packed.size());
    unsigned prefix = bands ? (Grades::bookWords + 1) * 4 : 0;
    unsigned pageBytes = ((bands ? Grades::bandWords : Grades::block) + 1) * 4;
    unsigned maxPages = bands ? Grades::directory : 65535;
    if (size <= prefix || (size - prefix) % pageBytes || size > prefix + maxPages * pageBytes) {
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
    auto bands = readPages(base + ".bands.zst", true);
    if (bands[0] != 0x31424645) {
        throw std::runtime_error("Invalid survey dictionary format");
    }
    const auto book = bands.begin() + 1;
    if (words.empty()) {
        words.resize(header);
        words.insert(words.end(), book, book + bookWords);
    } else if (!std::equal(book, book + bookWords, words.begin() + header)) {
        throw std::runtime_error("Inconsistent terrain dictionaries");
    }
    unsigned start = words.size();
    unsigned begin = start + directory + pages * block;
    unsigned count = (bands.size() - 1 - bookWords) / (bandWords + 1);
    words.resize(begin + count * bandWords);
    words[y * 4 + x] = start;
    transport[y * 4 + x] = start + directory + first * block;
    for (unsigned p = 0; p < pages; ++p) {
        // Earthworks can move the 10 m control points. Survey detail is
        // encoded relative to those controls and may only change the blend.
        bool crag = p >= first;
        auto src = crag ? rocks.data() + (p - first) * (block + 1) : roads.data() + p * (block + 1);
        unsigned key = *src++;
        if (key >= directory || words[start + key]) {
            throw std::runtime_error("Invalid or overlapping terrain pages");
        }
        words[start + key] = start + directory + p * block;
        auto dst = words.data() + words[start + key];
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
    for (unsigned p = 0; p < count; ++p) {
        auto src = bands.data() + 1 + bookWords + p * (bandWords + 1);
        unsigned key = *src++;
        if (key >= directory || words[start + key]) {
            throw std::runtime_error("Invalid or overlapping survey pages");
        }
        unsigned baseWord = begin + p * bandWords;
        words[start + key] = band | baseWord;
        std::copy_n(src, bandWords, words.data() + baseWord);
    }
}

void Terrain::load(std::span<const char *const> paths, int columns, Point southwestCentre) {
    // Decode the entire atlas before publishing any layout changes.
    // A reused Terrain may replace a previously populated tile with sea.
    values = resident::loadAtlas(paths, columns);
    regions = {};
    grades.words.clear();
    grades.transport.fill(0);
    width = columns * gridSide;
    for (unsigned i = 0; i < paths.size(); ++i) {
        const auto x = i % columns, y = i / columns;
        regions.set(x, y, paths[i] ? regionOf(paths[i]) : Region::sea);
        if (!paths[i]) {
            continue;
        }
        // A test atlas can repeat a tile. Reuse its absolute page addresses
        // and copy the already applied road anchors to the second height grid.
        unsigned prior = 0;
        while (prior < i && (!paths[prior] || paths[prior] != std::string_view(paths[i]))) {
            ++prior;
        }
        const auto u = prior % columns, v = prior / columns;
        if (prior == i || !grades.active(u * gridSide, v * gridSide)) {
            grades.read(paths[i], x, y, values, width);
            continue;
        }
        grades.words[4 * y + x] = grades.words[4 * v + u];
        grades.transport[4 * y + x] = grades.transport[4 * v + u];
        for (int j = 0; j < gridSide; ++j) {
            std::copy_n(&values[(v * gridSide + j) * width + u * gridSide], gridSide,
                        &values[(y * gridSide + j) * width + x * gridSide]);
        }
    }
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
