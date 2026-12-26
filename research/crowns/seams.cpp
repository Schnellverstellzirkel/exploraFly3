#include "detect.hpp"
#include <cstdio>

namespace {
using namespace treetops;

int64_t key(Crown c) {
    return int64_t(c.y) * 65536 + c.x;
}

auto collect(const Input &data, int offset) {
    std::vector<Crown> all;
    for (int y = offset; y < source::N; y += block) {
        for (int x = offset; x < source::N; x += block) {
            auto crop = detect(data, x, y, Method::envelope);
            all.insert(all.end(), crop.begin(), crop.end());
        }
    }
    std::sort(all.begin(), all.end(), [](Crown a, Crown b) { return key(a) < key(b); });
    int near = 0, duplicates = 0;
    for (size_t i = 0; i < all.size(); i++) {
        auto a = all[i];
        for (size_t j = i + 1; j < all.size() && all[j].y <= a.y + 16; ++j) {
            int u = all[j].x - a.x, v = all[j].y - a.y;
            near += std::abs(u) < 16 && u * u + v * v < 256;
            duplicates += u == 0 && v == 0;
        }
    }
    printf("offset %d m · %zu centres, %d pairs closer than 1 m and %d duplicate positions\n",
           offset, all.size(), near, duplicates);
    if (all.empty() || near || duplicates) {
        throw std::runtime_error("Missing or repeated envelopes");
    }
    return all;
}
} // namespace

int main() try {
    TIFFSetWarningHandler(nullptr);
    Input data;
    auto ref = collect(data, 0), shifted = collect(data, -block / 2);
    size_t i = 0, j = 0, both = 0, same = 0;
    while (i < ref.size() && j < shifted.size()) {
        auto a = ref[i], b = shifted[j];
        if (key(a) < key(b)) {
            ++i;
            continue;
        }
        if (key(b) < key(a)) {
            ++j;
            continue;
        }
        ++both;
        same += a.height == b.height && a.radius == b.radius;
        ++i;
        ++j;
    }
    printf("centre intersection %zu – %zu exact records, %.6f%% matched\n", both, same,
           100. * same / ref.size());
    if (same != ref.size() || same != shifted.size()) {
        throw std::runtime_error("Detection depends on tile offset");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
