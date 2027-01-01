#pragma once
#include "airfield_survey.hpp"
#include "read_pack.hpp"
#include "roadway.hpp"

namespace fly::test {
// CPU equivalent of Approach::surface on the game's terrain and road packs.
struct Site {
    HeightMesh ground;
    std::vector<RoadSpan> decks;
    double elevation;

    Site() {
        auto raw = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
        AirfieldSurvey survey(raw);
        RoadNetwork roads(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
        ground.build(survey.wide(), survey.local(), 220.f, .075f, roads.contacts());
        decks = std::move(roads.decks);
        elevation = survey.header.originElevation;
    }

    double surface(double x, double y) const {
        double z = ground.height(x, y);
        for (auto &deck : decks) {
            z = deck.elevation(x, y, z);
        }
        return z;
    }
};
} // namespace fly::test
