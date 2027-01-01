#pragma once
#include "height_mesh.hpp"

namespace fly {
// Reconstruct scanlines before building the adaptive surface. The two
// height arrays and the base material samples are losslessly coded.
// Dimensions and metric bounds travel with the data.
struct AirfieldSurvey {
    static constexpr uint32_t localSide = 1856, farSide = 1024, coverSide = 2048, levels = 12;
    static constexpr uint32_t valleySide = 2048, valleyLevels = 12;
    static constexpr size_t samples = size_t(coverSide) * coverSide;
    static constexpr size_t bytes =
        96 + 2 * (localSide * localSide + farSide * farSide) + 4 * samples;

    struct Header {
        char magic[8];
        uint32_t nearSize, farSize, airfieldSize, airfieldLevels;
        float nearBounds[6], farBounds[6], airfieldBounds[4];
        float originElevation, reserved;
    } header{};

    std::vector<uint16_t> inner, outer;
    std::vector<uint8_t> materials, valley;
    static AirfieldSurvey load();
    explicit AirfieldSurvey(std::span<uint8_t> encoded);
    HeightSurvey local() const;
    HeightSurvey wide() const;
    F4 nearDomain() const;
    F4 coverDomain() const;
};
} // namespace fly
