// Adapted DTM 10 survey data ©Kartverket, CC BY 4.0. See assets/SOURCES.md.
#include <tiffio.h>
#include <algorithm>
#include <cmath>
#include <string_view>
#include <queue>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
struct Survey {
    int w;
    double left, top;
    std::vector<float> samples;

    Survey(const char *path, int width, double easting, double northing)
        : w(width), left(easting), top(northing), samples(w * w) {
        TIFF *tif = TIFFOpen(path, "r");
        if (!tif) {
            throw std::runtime_error("Can't open DTM");
        }
        unsigned cols, rows, tw, th;
        uint16_t bits, fmt;
        TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &cols);
        TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &rows);
        TIFFGetField(tif, TIFFTAG_TILEWIDTH, &tw);
        TIFFGetField(tif, TIFFTAG_TILELENGTH, &th);
        TIFFGetField(tif, TIFFTAG_BITSPERSAMPLE, &bits);
        TIFFGetField(tif, TIFFTAG_SAMPLEFORMAT, &fmt);
        // Georeferences below are specific to the SHA-256-pinned PixelIsPoint tiles.
        if (cols != unsigned(w) || rows != cols || tw != 128 || th != 128 || bits != 32 ||
            fmt != SAMPLEFORMAT_IEEEFP) {
            throw std::runtime_error("Unexpected DTM layout");
        }
        std::vector<float> tile(tw * th);
        for (unsigned y = 0; y < rows; y += th) {
            for (unsigned x = 0; x < cols; x += tw) {
                if (TIFFReadTile(tif, tile.data(), x, y, 0, 0) !=
                    tsize_t(tw * th * sizeof(float))) {
                    throw std::runtime_error("Truncated DTM");
                }
                for (unsigned j = 0; j < std::min(th, rows - y); j++) {
                    std::copy_n(tile.data() + tw * j, std::min(tw, cols - x),
                                samples.data() + (y + j) * cols + x);
                }
            }
        }
        TIFFClose(tif);
    }

    double get(double easting, double northing) const {
        double x = (easting - left) * .1, y = (top - northing) * .1;
        int i = int(x), j = int(y);
        if (i < 0 || j < 0 || i + 1 >= w || j + 1 >= w) {
            throw std::runtime_error("Survey overrun");
        }
        auto row = [&](int n) {
            return std::lerp(double(samples[n * w + i]), double(samples[n * w + i + 1]), x - i);
        };
        auto h = std::lerp(row(j), row(j + 1), y - j);
        if (!std::isfinite(h) || h < -20 || h > 2500) {
            throw std::runtime_error("Missing or corrupt height");
        }
        return h;
    }
};

constexpr int n = 4096, cx = 397000, cy = 6879200;
constexpr int width = 41, first = 399800;
using Strip = std::vector<double>;

double cost(double a, double b) {
    return 1 / (.5 + std::max(a, b));
}

// Spread the blend along the least-disagreement directions. On each edge,
// changes in f introduce at most max(|B-A|) * |df| of artificial relief.
// The reciprocal of that maximum is a distance in which f should be smooth.
Strip distances(const Strip &gap, int start) {
    using Item = std::pair<double, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    Strip d(gap.size(), 1e30);
    for (int y = 0; y < n; y++) {
        d[y * width + start] = 0;
        queue.emplace(0, y * width + start);
    }
    while (!queue.empty()) {
        auto [v, i] = queue.top();
        queue.pop();
        if (v != d[i]) {
            continue;
        }
        auto move = [&](int j) {
            double next = v + cost(gap[i], gap[j]);
            if (d[j] > next) {
                d[j] = next;
                queue.emplace(next, j);
            }
        };
        if (i % width > 0) {
            move(i - 1);
        }
        if (i % width < width - 1) {
            move(i + 1);
        }
        if (i >= width) {
            move(i - width);
        }
        if (i < (n - 1) * width) {
            move(i + width);
        }
    }
    return d;
}

Strip weights(const Survey &west, const Survey &east) {
    Strip gap(n * width);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < width; x++) {
            double e = first + 10 * x, m = cy + 10 * (y - n / 2);
            gap[y * width + x] = std::abs(west.get(e, m) - east.get(e, m));
        }
    }
    auto left = distances(gap, 0), right = distances(gap, width - 1);
    Strip f(n * width);
    double bound = 0;
    for (int i = 0; i < n * width; i++) {
        f[i] = left[i] / (left[i] + right[i]);
        bound = std::max(bound, .1 / (left[i] + right[i]));
    }
    auto measure = [&](bool adapt) {
        double worst = 0, rms = 0;
        int count = 0;
        auto weight = [&](int i) {
            double t = double(i % width) / (width - 1);
            return adapt ? f[i] : t * t * (3 - 2 * t);
        };
        auto edge = [&](int i, int j) {
            double extra = std::max(gap[i], gap[j]) * std::abs(weight(i) - weight(j)) * .1;
            worst = std::max(worst, extra);
            rms += extra * extra;
            count++;
        };
        for (int i = 0; i < n * width; i++) {
            if (i % width > 0) {
                edge(i, i - 1);
            }
            if (i >= width) {
                edge(i, i - width);
            }
        }
        printf("%s · %d edges · rms %.6f, peak %.6f m/m\n", adapt ? "weighted" : "smoothstep",
               count, std::sqrt(rms / count), worst);
        if (adapt && worst > bound + 1e-10) {
            throw std::runtime_error("Seam bound violated");
        }
    };
    printf("©Kartverket · %zu aligned samples · max |Δz| %.3f m · bound %.6f m/m\n", gap.size(),
           *std::max_element(gap.begin(), gap.end()), bound);
    measure(false);
    measure(true);
    return f;
}

void save(const char *path, const std::vector<float> &heights) {
    auto file = fopen(path, "wb");
    if (!file || fwrite(heights.data(), sizeof(float), heights.size(), file) != heights.size() ||
        fclose(file)) {
        throw std::runtime_error("Failed to write height field");
    }
}

// The two aligned tiles meet at y=6850000. Keep both out of their outer
// 15 m strip and taper between matching pixel centres over the overlap.
void oldedalen(const char *north, const char *south, const char *output) {
    Survey top(north, 5042, 349795, 6900205), low(south, 5042, 349795, 6850205);
    std::vector<float> heights(n * n);
    for (int y = 0; y < n; y++) {
        int m = 6845000 + 10 * (y - n / 2);
        double t = std::clamp((m - 6849810.) / 380., 0., 1.);
        t = t * t * (3 - 2 * t);
        for (int x = 0; x < n; x++) {
            int e = 379200 + 10 * (x - n / 2);
            double a = t < 1 ? low.get(e, m) : 0., b = t > 0 ? top.get(e, m) : 0.;
            heights[y * n + x] = float(std::lerp(a, b, t));
        }
    }
    save(output, heights);
}
} // namespace

int main(int argc, char **argv) try {
    TIFFSetWarningHandler(nullptr);
    if (argc == 5 && std::string_view(argv[4]) == "--oldedalen") {
        oldedalen(argv[1], argv[2], argv[3]);
        return 0;
    }
    if (argc != 4) {
        return 2;
    }
    Survey west(argv[1], 5042, 349795, 6900205), east(argv[2], 5041, 399800, 6900200);
    auto blend = weights(west, east);
    std::vector<float> heights(n * n);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            int m = cy + 10 * (y - n / 2), e = cx + 10 * (x - n / 2);
            int k = (e - first) / 10;
            double f = blend[y * width + std::clamp(k, 0, width - 1)];
            double a = f < 1 ? west.get(e, m) : 0.;
            double b = f > 0 ? east.get(e, m) : 0.;
            heights[y * n + x] = float(std::lerp(a, b, f));
        }
    }
    save(argv[3], heights);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
