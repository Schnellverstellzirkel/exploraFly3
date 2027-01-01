#include "markings.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace fly {
std::vector<F4> prepareMarkings(std::span<const uint8_t> data) {
    struct Header {
        char magic[8];
        uint32_t count[2];
    };

    struct Stroke {
        float a, b, left, right, endLeft, endRight;
    };

    static_assert(sizeof(Header) == 16 && sizeof(Stroke) == 24);
    Header header;
    if (data.size() < sizeof header) {
        throw std::runtime_error("Truncated marking header");
    }
    std::memcpy(&header, data.data(), sizeof header);
    data = data.subspan(sizeof header);
    bool coloured = !std::memcmp(header.magic, "EFINK002", 8);
    if ((!coloured && std::memcmp(header.magic, "EFINK001", 8)) || header.count[0] > 128 ||
        header.count[1] > 128) {
        throw std::runtime_error("Invalid marking pack");
    }
    unsigned total = header.count[0] + header.count[1];
    unsigned bytes = coloured ? (total + 7) / 8 : 0;
    if (data.size() != sizeof(Stroke) * total + bytes) {
        throw std::runtime_error("Invalid marking pack");
    }
    auto colours = data.last(bytes);

    std::vector<F4> ink(2);
    for (unsigned set = 0; set < 2; ++set) {
        const auto count = header.count[set];
        std::array<Stroke, 128> shapes;
        std::memcpy(shapes.data(), data.data(), count * sizeof(Stroke));
        data = data.subspan(count * sizeof(Stroke));
        float last = 0.f;
        for (unsigned i = 0; i < count; ++i) {
            auto s = shapes[i];
            if (!(s.a >= (i ? shapes[i - 1].a : 0.f) && s.b <= 4096.f && s.b - s.a >= .001f &&
                  s.left >= -64.f && s.left <= s.right && s.right <= 64.f && s.endLeft >= -64.f &&
                  s.endLeft <= s.endRight && s.endRight <= 64.f)) {
                throw std::runtime_error("Invalid marking span");
            }
            last = std::max(last, s.b);
        }
        // The starts are sorted. Ends may be out of order when a
        // short stroke is nested in a longer adjacent one.
        constexpr float cell = 8.f;
        unsigned n = std::max(1u, unsigned(std::ceil(last / cell)));
        unsigned first = ink.size() + n;
        ink[set] = {float(ink.size()), float(n - 1), 1.f / cell, 0.f};
        for (unsigned j = 0, lo = 0, hi = 0; j < n; ++j) {
            while (lo < count && shapes[lo].b <= j * cell) {
                ++lo;
            }
            while (hi < count && shapes[hi].a < (j + 1) * cell) {
                ++hi;
            }
            float left = 64.f, right = -64.f;
            for (auto k = lo; k < hi; ++k) {
                auto s = shapes[k];
                left = std::min({left, s.left, s.endLeft});
                right = std::max({right, s.right, s.endRight});
            }
            ink.push_back({float(first + 2 * lo), float(first + 2 * hi), left, right});
        }
        for (unsigned i = 0; i < count; ++i) {
            auto s = shapes[i];
            ink.push_back({s.a, s.b, std::min(s.left, s.endLeft), std::max(s.right, s.endRight)});
            // Winding encodes paint colour without enlarging the GPU record.
            unsigned bit = i + (set ? header.count[0] : 0);
            if (coloured && (colours[bit / 8] & (1u << (bit % 8)))) {
                std::swap(s.left, s.right);
                std::swap(s.endLeft, s.endRight);
            }
            ink.push_back({s.left, s.right, (s.endLeft - s.left) / (s.b - s.a),
                           (s.endRight - s.right) / (s.b - s.a)});
        }
    }
    return ink;
}
} // namespace fly
