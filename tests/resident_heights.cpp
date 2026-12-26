#include "terrain.hpp"
#include <zstd.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <unistd.h>

using namespace fly;

namespace {
void require(bool ok, const char *reason) {
    if (!ok) {
        throw std::runtime_error(reason);
    }
}

struct File {
    FILE *p = std::tmpfile();
    char path[80]{};

    File() {
        require(p, "Cannot create scratch file");
        std::snprintf(path, sizeof path, "/proc/self/fd/%d", fileno(p));
    }

    File(const File &) = delete;

    ~File() {
        if (p) {
            std::fclose(p);
        }
    }

    void add(const void *data, size_t n) {
        require(std::fwrite(data, 1, n, p) == n && !std::fflush(p), "Cannot write scratch file");
    }
};

struct Encoder {
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> context{ZSTD_createCCtx(), ZSTD_freeCCtx};
    size_t capacity = ZSTD_compressBound(gridArea * 2);
    std::unique_ptr<uint8_t[]> buffer = std::make_unique_for_overwrite<uint8_t[]>(capacity);

    Encoder() {
        require(
            context &&
                !ZSTD_isError(ZSTD_CCtx_setParameter(context.get(), ZSTD_c_checksumFlag, 1)) &&
                !ZSTD_isError(ZSTD_CCtx_setParameter(context.get(), ZSTD_c_contentSizeFlag, 0)) &&
                !ZSTD_isError(ZSTD_CCtx_setParameter(context.get(), ZSTD_c_compressionLevel, 1)),
            "Encoder initialization failed");
    }

    size_t encode(const uint8_t *src, size_t size) {
        size_t used = ZSTD_compress2(context.get(), buffer.get(), capacity, src, size);
        require(!ZSTD_isError(used), "Cannot encode residuals");
        return used;
    }
};

void rejected(const char *path) {
    try {
        (void)loadHeights(path);
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Invalid tile accepted");
}
} // namespace

int main() try {
    constexpr size_t plane = gridArea, bytes = plane * 2;
    std::vector<uint8_t> bits(bytes + 1);
    // Exercise every residual code, then a low-entropy two-dimensional pattern.
    for (size_t i = 0; i < plane; ++i) {
        uint16_t z = i < 65536 ? uint16_t(i) : uint16_t(3 * (i % 71) + 257 * (i / 4096 % 11));
        bits[i] = uint8_t(z);
        bits[i + plane] = uint8_t(z >> 8);
    }
    Heights expected(plane);
    restore(bits.data(), expected.data());

    File tile;
    Encoder enc;
    tile.add("EFH1", 4);
    constexpr size_t split = plane + 127;
    auto first = enc.encode(bits.data(), split);
    tile.add(enc.buffer.get(), first);
    auto second = enc.encode(bits.data() + split, bytes - split);
    tile.add(enc.buffer.get(), second);
    require(loadHeights(tile.path) == expected, "Split unknown-length frames");
    Terrain t;
    const char *atlas[] = {nullptr, tile.path, tile.path, nullptr};
    t.load(atlas, 2, {330., 44., 0.});
    require(t.width == gridSide * 2 && t.height == gridSide * 2 &&
                t.origin.x == 330. - regionWidth / 2 && t.origin.y == 44. - regionWidth / 2 &&
                t.regions.at(0, 0) == Region::sea && t.regions.at(1, 1) == Region::sea &&
                t.regions.at(1, 0) == Region::fjord,
            "Sea layout");
    for (int y = 0; y < t.height; y++) {
        const auto *row = t.values.data() + y * t.width;
        const auto *reference = expected.data() + (y % gridSide) * gridSide;
        bool south = y < gridSide;
        auto wet = row + (south ? 0 : gridSide);
        auto dry = row + (south ? gridSide : 0);
        require(std::equal(reference, reference + gridSide, dry) &&
                    std::all_of(wet, wet + gridSide, [](auto code) { return !code; }),
                "Strided tile contents");
    }
    const char *sea[] = {nullptr};
    t.load(sea, 1);
    require(t.values.size() == plane &&
                std::all_of(t.values.begin(), t.values.end(), [](auto code) { return !code; }),
            "Reused nonempty atlas retained stale sea heights");
    t.values[5] = 5555;
    t.load(sea, 1);
    require(t.values[5] == 0 && t.ground({0, 0, 9}) == 0 && t.elevation(0, 0) == -128.,
            "Single sea reload");

    // Wrong payload lengths on either side of the final 128 KiB boundary.
    for (int delta : {-131072, -1, 1}) {
        File bad;
        bad.add("EFH1", 4);
        auto n = enc.encode(bits.data(), bytes + delta);
        bad.add(enc.buffer.get(), n);
        rejected(bad.path);
    }
    File damaged;
    damaged.add("EFH1", 4);
    auto n = enc.encode(bits.data(), bytes);
    damaged.add(enc.buffer.get(), n - 1);
    rejected(damaged.path);
    uint8_t broken = enc.buffer[n - 1] ^ 1;
    damaged.add(&broken, 1);
    rejected(damaged.path);

    auto before = t.values.data();
    const char *invalid[] = {tile.path, damaged.path};
    bool failed = false;
    try {
        t.load(invalid, 2);
    } catch (const std::runtime_error &) {
        failed = true;
    }
    require(failed && before == t.values.data() && t.width == gridSide &&
                t.regions.at(0, 0) == Region::sea,
            "Partial atlas published after decode error");
    std::printf(
        "EFH1 · %zu values · split frames · sea padding · reload · size/checksum/rollback\n",
        plane * 4);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
