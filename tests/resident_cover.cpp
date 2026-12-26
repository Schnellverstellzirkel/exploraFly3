#include "survey.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <zstd.h>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void matches(const char *file, const std::vector<uint16_t> &data) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    require(bool(in), "Missing comparison cover");
    auto size = in.tellg();
    std::vector<uint8_t> compressed(size);
    require(bool(in.seekg(0).read(reinterpret_cast<char *>(compressed.data()), size)),
            "Cover read");
    std::vector<uint16_t> expected(gridArea);
    require(ZSTD_decompress(expected.data(), gridArea * 2, compressed.data(), size) == gridArea * 2,
            "Cover decode");
    require(data == expected, "Wrong cover source");
}
} // namespace

int main(int argc, char **argv) try {
    require(argc == 3, "usage: resident-cover HEIGHT.efh COVER.veg");
    Terrain field;
    Survey survey;
    field.loadFjord();
    survey.read(field);
    matches("assets/fjord.veg", survey.cells[0]);
    field.loadSurvey(argv[1], {35, 14, 0});
    require(field.surveyPath == argv[2] && field.width == gridSide && field.height == gridSide &&
                field.origin.x == 35 - regionWidth * .5 &&
                field.origin.y == 14 - regionWidth * .5 && field.regions.at(0, 0) == Region::fjord,
            "Custom terrain layout");
    survey.read(field);
    matches(argv[2], survey.cells[0]);
    require(survey.cells[1].empty(), "Unrelated survey");
    auto old = survey.cells[0].data();
    survey.read(field);
    require(survey.cells[0].data() == old, "Repeated cover decoded");
    field.surveyPath += ".missing";
    bool rejected = false;
    try {
        survey.read(field);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    require(rejected && old == survey.cells[0].data(), "Failed import replaced previous cover");
    field.loadFjord();
    require(field.surveyPath.empty(), "Stale source after reload");
    survey.read(field);
    matches("assets/fjord.veg", survey.cells[0]);
    field.regions.set(0, 0, Region::dunes);
    survey.read(field);
    require(survey.cells[0].empty() && survey.cells[1].empty(), "Stale data on dry region");
    std::puts("Alternate survey · 16,777,216 matching texels · standard → alternate → missing → "
              "standard → dry");
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
