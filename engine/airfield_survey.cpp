#include "airfield_survey.hpp"
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
template <class T> void restore(T *p, uint32_t n) {
    for (uint32_t y = 1; y < n; ++y) {
        auto row = p + n * y;
        auto prev = row - n;
        for (uint32_t i = 0; i < n; ++i) {
            row[i] += prev[i];
        }
    }
}

F4 domain(const float *bounds) {
    return {bounds[0], bounds[2], bounds[1] - bounds[0], bounds[3] - bounds[2]};
}

HeightSurvey grid(const std::vector<uint16_t> &data, uint32_t side, const float *bounds) {
    return {{reinterpret_cast<const uint8_t *>(data.data()), data.size() * sizeof(uint16_t)},
            int(side),
            bounds[0],
            bounds[2],
            (bounds[1] - bounds[0]) / side,
            bounds[4],
            bounds[5] - bounds[4]};
}
} // namespace

AirfieldSurvey::AirfieldSurvey(std::span<uint8_t> encoded) {
    static_assert(sizeof(Header) == 96 && coverSide == (1u << (levels - 1)));
    if (encoded.size() != bytes) {
        throw std::runtime_error("Wrong airfield payload size");
    }
    std::memcpy(&header, encoded.data(), sizeof(header));
    auto square = [](const float *b) {
        return b[1] > b[0] && b[1] - b[0] == b[3] - b[2] &&
               std::isfinite(b[1] + b[0] + b[2] + b[3]);
    };
    constexpr float wideBounds[]{-20480, 20480, -6000, 34960, -192, 320};
    if (std::memcmp(header.magic, "EFKERR02", 8) != 0 || header.nearSize != localSide ||
        header.farSize != farSide || header.airfieldSize != coverSide ||
        header.airfieldLevels != levels || !square(header.nearBounds) ||
        !std::isfinite(header.originElevation) || std::abs(header.originElevation) > 9000 ||
        !square(header.airfieldBounds) || header.nearBounds[4] != -64 ||
        header.nearBounds[5] != 192 ||
        !std::equal(std::begin(wideBounds), std::end(wideBounds), header.farBounds)) {
        throw std::runtime_error("Invalid airfield survey header");
    }
    auto data = encoded.data() + sizeof(Header);
    auto unpack = [&](std::vector<uint16_t> &v, uint32_t n) {
        v.resize(n * n);
        std::memcpy(v.data(), data, v.size() * sizeof(uint16_t));
        restore(v.data(), n);
        data += v.size() * sizeof(uint16_t);
    };
    unpack(inner, localSide);
    unpack(outer, farSide);
    for (uint32_t c = 0; c < 4; ++c) {
        restore(data + c * samples, coverSide);
    }
    materials.resize(4 * (4 * samples - 1) / 3);
    for (size_t i = 0; i < samples; ++i) {
        materials[4 * i] = data[i];
        materials[4 * i + 1] = data[samples + i];
        materials[4 * i + 2] = data[2 * samples + i];
        materials[4 * i + 3] = data[3 * samples + i];
    }
    // Linear box integration of the four physical parameters. Use ties
    // to even so the average does not drift up the pyramid.
    uint8_t *level = materials.data();
    for (uint32_t n = coverSide; n > 1; n >>= 1) {
        auto next = level + n * n * 4;
        for (uint32_t j = 0; j < n / 2; ++j) {
            auto a = level + (2 * j * n) * 4, b = a + 4 * n;
            for (uint32_t i = 0; i < n / 2; ++i) {
                for (uint32_t c = 0; c < 4; ++c) {
                    unsigned k = i * 8 + c;
                    unsigned v = a[k] + a[k + 4] + b[k] + b[k + 4];
                    next[(j * n / 2 + i) * 4 + c] = uint8_t((v + 1 + ((v >> 2) & 1)) >> 2);
                }
            }
        }
        level = next;
    }
}

HeightSurvey AirfieldSurvey::local() const {
    using vec4 = F4;
#include "../shaders/airfield_layout.inc"
    static const HeightSurvey::Band strips[]{{runway12, halfWidth12, .003f},
                                             {runway03, halfWidth03, .003f}};
    HeightSurvey result = grid(inner, localSide, header.nearBounds);
    result.bands = strips;
    return result;
}

HeightSurvey AirfieldSurvey::wide() const {
    return grid(outer, farSide, header.farBounds);
}

F4 AirfieldSurvey::nearDomain() const {
    return domain(header.nearBounds);
}

F4 AirfieldSurvey::coverDomain() const {
    return domain(header.airfieldBounds);
}
} // namespace fly
