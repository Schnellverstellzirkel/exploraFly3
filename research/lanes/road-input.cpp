#include "resident_runs.hpp"
#include "../../tools/survey-input.hpp"
#include <fstream>
#include <string>
using namespace fly;

int main() {
    TIFFSetWarningHandler(nullptr);
    source::Canopy lidar;
    std::ofstream obs(".cache/lanes/olden.raw", std::ios::binary);
    obs.write(reinterpret_cast<const char *>(lidar.ground.data()), gridArea * 4);
    if (!obs) {
        return 1;
    }
    for (std::string id : {"olden", "fjord"}) {
        Terrain field;
        field.width = field.height = gridSide;
        field.values = loadHeights(("assets/" + id + ".efh").c_str());
        field.regions.set(0, 0, regionOf(id + ".efh"));
        Lakes lakes;
        resident::Runs runs;
        runs.find(field, lakes.bodies);
        lakes.water.resize(gridArea);
        for (auto r : runs.spans) {
            std::fill(lakes.water.begin() + r.y * gridSide + r.left,
                      lakes.water.begin() + r.y * gridSide + r.right, 1);
        }
        std::ofstream out(".cache/lanes/" + id + ".base", std::ios::binary);
        out.write(reinterpret_cast<const char *>(field.values.data()), gridArea * 2);
        out.write(reinterpret_cast<const char *>(lakes.water.data()), gridArea);
        if (!out) {
            return 1;
        }
    }
}
