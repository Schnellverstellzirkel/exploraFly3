#pragma once
#include <bit>
#include <array>
#include <cstdint>

namespace fly::village {
// Little-endian EFB1, all coordinates relative to the centre of one terrain region.
// A row is an inferred roof print. The renderer adds the wall setback, details and
// supports against the actual loaded terrain. No absolute single-precision positions.
enum class Use : uint8_t { home, barn, cabin, store, boat };

using TreadCurve = std::array<uint16_t, 16>;

struct Header {
    uint32_t magic = 0x31424645; // EFB1
    uint32_t count{};
    uint32_t region{};
    uint32_t reserved{};
};

struct Roof {
    int32_t east{}, north{};   // 1/64 m
    uint16_t turn{};           // unsigned turns / 65536, CCW from east
    uint8_t length{}, width{}; // 1/4 m
    uint8_t eave{}, rise{};    // 1/16 m over local terrain and eave respectively
    Use use{};
    uint8_t variant{};

    constexpr bool valid() const {
        constexpr int32_t limit = 20480 * 64;
        return east >= -limit && east < limit && north >= -limit && north < limit && length >= 12 &&
               width >= 10 && eave >= 12 && rise >= 1 && rise <= width * 3 && use <= Use::boat;
    }
};

static_assert(sizeof(Roof) == 16 && sizeof(Header) == 16);
static_assert(std::endian::native == std::endian::little);
} // namespace fly::village
