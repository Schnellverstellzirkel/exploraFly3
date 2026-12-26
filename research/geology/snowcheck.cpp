// Validate the snow estimator across both islands on clear classified surfaces.
// Labels from the same observation are a consistency check only.
#include "snow.hpp"
#include "heights.hpp"
#include <cstdio>

namespace {
using namespace source;
using namespace fly;

struct Count {
    int positive = 0, negative = 0, tp = 0, fp = 0, wet = 0, water = 0;
    double area = 0.;

    void add(uint8_t klass, float f) {
        if (klass != 11 && klass != 6 && klass != 5 && klass != 4) {
            return;
        }
        bool snow = klass == 11;
        positive += snow;
        negative += !snow;
        tp += snow && f >= .5f;
        fp += !snow && f >= .5f;
        wet += klass == 6 && f >= .5f;
        water += klass == 6;
        area += f;
    }

    void show(const char *test) const {
        printf(
            "%14s   clear %d   IoU %.4f   precision %.4f   recall %.4f   water %d/%d   mean %.4f\n",
            test, positive + negative, double(tp) / std::max(1, positive + fp),
            double(tp) / std::max(1, tp + fp), double(tp) / std::max(1, positive), wet, water,
            area / std::max(1, positive + negative));
    }
};

std::vector<uint8_t> labels(int e, int n) {
    constexpr int half = N / 2, width = 5490, overlap = 4998;
    int x0 = (e - 5 * N - 300000) / 20;
    int y0 = (6900000 - n - 5 * N) / 20;
    std::vector<uint8_t> data(half * half);
    auto read = [&](const char *zone, int left, int end, int offset) {
        std::string file =
            std::string(".cache/geology/snow/S2B_32V") + zone + "_20180608_1_L2A-SCL.tif";
        std::unique_ptr<TIFF, decltype(&TIFFClose)> src(TIFFOpen(file.c_str(), "r"), TIFFClose);
        constexpr int side = 512;
        if (!src || TIFFTileSize(src.get()) != side * side) {
            throw std::runtime_error("Run research/geology/early --check first");
        }
        std::vector<uint8_t> block(side * side);
        for (int y = y0 / side * side; y < y0 + half; y += side) {
            for (int x = (left - offset) / side * side; x < end - offset; x += side) {
                if (TIFFReadTile(src.get(), block.data(), x, y, 0, 0) != tsize_t(block.size())) {
                    throw std::runtime_error("Truncated SCL block");
                }
                int first = std::max(left - offset, x), last = std::min(end - offset, x + side);
                for (int j = std::max(y, y0); j < std::min(y0 + half, y + side); j++) {
                    std::copy_n(&block[(j - y) * side + first - x], last - first,
                                &data[(half - 1 + y0 - j) * half + (first + offset - x0)]);
                }
            }
        }
    };
    constexpr int split = (width + overlap) / 2;
    read("LP", x0, std::min(split, x0 + half), 0);
    if (x0 + half > split) {
        read("MP", split, x0 + half, overlap);
    }
    return data;
}

void check(const char *name, int e, int n) {
    auto field = loadHeights((std::string("assets/") + name + ".efh").c_str());
    auto truth = labels(e, n);
    Spectra july(e, n), june(e, n, true);
    if (!june.red.empty() || !june.nir.empty() || july.red.empty() || july.nir.empty()) {
        throw std::runtime_error("Spectral bands mismatch");
    }
    Count late, raw, early, masked;
    int suspicious = 0;
    for (int y = 1; y < N - 1; y++) {
        for (int x = 1; x < N - 1; x++) {
            int i = x + y * N;
            float a = altitude(field[i]), b = altitude(field[i + 1]), c = altitude(field[i + N]),
                  d = altitude(field[i + N + 1]);
            if (a + b + c + d <= 0 || !june.green[i] || !june.swir[i]) {
                continue;
            }
            float dx = (b + d - a - c) * .05f, dy = (c + d - a - b) * .05f;
            float nz = 1 / std::sqrt(1 + dx * dx + dy * dy);
            float lit =
                (.736f * nz + .4f) / (std::max(0.f, (.736f - .114f * dx + .667f * dy) * nz) + .4f);
            float summer =
                .5f + .5f * std::tanh(2.65f * index2(july.green[i], july.swir[i]) - 1.42f);
            summer *= smooth(650, 1450, july.red[i] * lit) * smooth(350, 1200, july.nir[i] * lit);
            float ndsi = index2(june.green[i], june.swir[i]);
            float base = .5f + .5f * std::tanh(2.65f * ndsi - 1.42f);
            float seasonal = earlySnow(june, july, i, dx, dy, nz, lit, summer);
            if (!(seasonal >= summer && seasonal <= 1.f)) {
                throw std::runtime_error("Invalid seasonal fraction");
            }
            auto label = truth[x / 2 + (y / 2) * (N / 2)];
            late.add(label, summer);
            raw.add(label, base);
            early.add(label, seasonal);
            masked.add(label, std::round(15 * seasonal) / 15);
            suspicious += label == 11 && ndsi < 0;
        }
    }
    printf("%s · %d / %d SCL snow pixels with negative NDSI\n", name, suspicious, early.positive);
    late.show("July");
    raw.show("June NDSI");
    early.show("paired");
    masked.show("4-bit");
    if (early.tp <= late.tp || early.wet * 5 > raw.wet || masked.tp != early.tp ||
        masked.fp != early.fp) {
        throw std::runtime_error("Seasonal regression");
    }
}
} // namespace

int main() try {
    TIFFSetWarningHandler(nullptr);
    check("fjord", fjordX, fjordY);
    check("olden", oldX, oldY);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
