#include "resident_heights.hpp"
#include "terrain.hpp"
#include <stdexcept>

namespace fly {
void Terrain::load(std::span<const char *const> paths, int columns, Point southwestCentre) {
    // Decode the entire atlas before publishing any layout changes.
    // A reused Terrain may replace a previously populated tile with sea.
    values = resident::loadAtlas(paths, columns);
    regions = {};
    for (unsigned i = 0; i < paths.size(); ++i) {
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
