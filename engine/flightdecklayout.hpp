#pragma once
#include "flightdeck.hpp"
#include "flightdecktype.hpp"
#include <cstddef>

namespace fly::deck {
// Matching std430 layout in flightdeck.comp. Each invocation owns exactly
// one output pixel at a time. No two pieces may cover the same pixel.
enum Shape : uint32_t { paper, solid, text, graph, stick, hint };

struct Piece {
    uint32_t xy, wh, uv, paint;
};

struct Packet {
    float roll, pitch, yaw, unused;
    uint32_t graphWidth, graphHeight, stickWidth, stickHeight;
    uint32_t samples[32];
    Piece pieces[4096];
};

static_assert(offsetof(Packet, pieces) == 160 && sizeof(Piece) == 16);

// Help occupies a stable prefix of a frame slot. A hit only rewrites
// the live instruments after it. Slots never share host writes.
struct GuideCache {
    VkExtent2D size{};
    int mode{};
    bool performance{}, telemetry{};
    int pieces{};
    size_t length{};
    char credit[160]{};
};

struct Instruments {
    double knots, feet, clearance, heading, bank, throttle;
    float roll, pitch, yaw;
    std::string_view status;
};

Instruments read(const FlightdeckData &input);
uint32_t layout(Packet &out, const Type &type, VkExtent2D size, const FlightdeckData &input,
                GuideCache *cache = nullptr);
} // namespace fly::deck
