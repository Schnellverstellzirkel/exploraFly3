#include "airfield_survey.hpp"
#include "read_pack.hpp"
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

void integrate(std::vector<uint8_t> &materials, const uint8_t *data, uint32_t side) {
    const size_t samples = size_t(side) * side;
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
    for (uint32_t n = side; n > 1; n >>= 1) {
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
    integrate(materials, data, coverSide);
}

AirfieldSurvey AirfieldSurvey::load() {
    auto data = readPack("assets/kerrville.ground.zst", bytes, true);
    AirfieldSurvey field(data);
    // Extend the same manifold behind the runway and out to both sides.
    // The existing grid begins 256 columns and 512 rows into the new one.
    constexpr int side = 1536, x0 = 256, y0 = 512, hills = side / 4;
    constexpr size_t weights = 8 + 2 * hills * hills;
    constexpr size_t surface = weights + side * side;
    static_assert(valleySide == (1u << (valleyLevels - 1)));
    data = readPack("assets/kerrville.valley.zst", surface + 4 * valleySide * valleySide, true);
    if (std::memcmp(data.data(), "EFVALE01", 8)) {
        throw std::runtime_error("Invalid valley survey header");
    }
    integrate(field.valley, data.data() + surface, valleySide);

    // In units of the 40 m grid, upsample the wider 160 m survey.
    // Both height codes have the original scale and vertical datum.
    HeightSurvey background{{data.data() + 8, weights - 8}, hills, 0, 0, 4, 0, 65535};
    std::vector<uint16_t> region(side * side);
    for (int j = 0; j < side; ++j) {
        int y = std::clamp(j - y0, 0, int(farSide) - 1);
        for (int i = 0; i < side; ++i) {
            int x = std::clamp(i - x0, 0, int(farSide) - 1);
            uint16_t height = field.outer[y * farSide + x];
            // The original survey ends inside its rectangular raster.
            // Retain every measured height and blend only outside it.
            auto weight = data[weights + j * side + i];
            if (weight) {
                float z = background.sample(i + .5f, j + .5f);
                height = uint16_t(std::lround(std::lerp(float(height), z, weight / 255.f)));
            }
            region[j * side + i] = height;
        }
    }
    field.outer.swap(region);
    field.header.farSize = side;
    auto b = field.header.farBounds;
    b[0] -= x0 * 40;
    b[2] -= y0 * 40;
    b[1] = b[0] + side * 40;
    b[3] = b[2] + side * 40;
    return field;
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
    return grid(outer, header.farSize, header.farBounds);
}

F4 AirfieldSurvey::nearDomain() const {
    return domain(header.nearBounds);
}

F4 AirfieldSurvey::coverDomain() const {
    return domain(header.airfieldBounds);
}
} // namespace fly
