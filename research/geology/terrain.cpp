// Build the 10 m terrain from newer surveys, retaining the level-water
// reference of the older terrain. All measures are in metres in ETRS89.
// Data adapted from ©Kartverket CC BY 4.0, see research/geology/README.md.
#include <tiffio.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace {
constexpr int N = 4096, half = N / 2, count = N * N;
using Field = std::vector<float>;

Field readReference(const char *path) {
    Field f(count);
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        throw std::runtime_error("Missing DTM 10");
    }
    bool ok = fread(f.data(), sizeof(float), f.size(), fp) == f.size() && fgetc(fp) == EOF;
    fclose(fp);
    if (!ok || std::any_of(f.begin(), f.end(), [](float h) { return !(h >= -20 && h <= 2500); })) {
        throw std::runtime_error("Invalid DTM 10");
    }
    return f;
}

void readTile(const char *file, int left, int south, Field &data) {
    TIFF *src = TIFFOpen(file, "r");
    if (!src) {
        throw std::runtime_error("Missing NDH data");
    }
    uint32_t cols = 0, rows = 0, w = 0, h = 0;
    uint16_t bits = 0, fmt = 0, samples = 0;
    TIFFGetField(src, TIFFTAG_IMAGEWIDTH, &cols);
    TIFFGetField(src, TIFFTAG_IMAGELENGTH, &rows);
    TIFFGetField(src, TIFFTAG_TILEWIDTH, &w);
    TIFFGetField(src, TIFFTAG_TILELENGTH, &h);
    TIFFGetField(src, TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetField(src, TIFFTAG_SAMPLEFORMAT, &fmt);
    TIFFGetField(src, TIFFTAG_SAMPLESPERPIXEL, &samples);
    if (cols != half || rows != cols || bits != 32 || samples != 1 || fmt != SAMPLEFORMAT_IEEEFP ||
        w != 128 || h != 128) {
        TIFFClose(src);
        throw std::runtime_error("Expected 2048² NDH Float32");
    }
    uint64_t *sizes = nullptr, *offsets = nullptr;
    if (!TIFFGetField(src, TIFFTAG_TILEBYTECOUNTS, &sizes) ||
        !TIFFGetField(src, TIFFTAG_TILEOFFSETS, &offsets)) {
        TIFFClose(src);
        throw std::runtime_error("Missing TIFF block table");
    }
    std::array<float, 128 * 128> tile;
    for (uint32_t y = 0; y < rows; y += h) {
        for (uint32_t x = 0; x < cols; x += w) {
            // A sparse TIFF explicitly records an empty tile as offset
            // and length both zero. This is different from a short read.
            auto id = TIFFComputeTile(src, x, y, 0, 0);
            if (!sizes[id] && !offsets[id]) {
                continue;
            }
            if (TIFFReadTile(src, tile.data(), x, y, 0, 0) != tsize_t(sizeof(tile))) {
                TIFFClose(src);
                throw std::runtime_error("Truncated NDH tile");
            }
            for (uint32_t j = 0; j < h; j++) {
                int target = left + x + N * (south + half - 1 - y - j);
                std::copy_n(tile.data() + j * w, w, data.data() + target);
            }
        }
    }
    TIFFClose(src);
}

void save(const char *path, const Field &f) {
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        throw std::runtime_error("Cannot open output");
    }
    bool ok = fwrite(f.data(), sizeof(float), f.size(), fp) == f.size();
    if (fclose(fp) != 0 || !ok) {
        throw std::runtime_error("Short height field write");
    }
}

template <typename F> inline void neighbors(int i, F visit) {
    if (i % N != 0) {
        visit(i - 1);
    }
    if (i % N != N - 1) {
        visit(i + 1);
    }
    if (i >= N) {
        visit(i - N);
    }
    if (i < count - N) {
        visit(i + N);
    }
}

// NDH has zero-valued blocks under some water bodies, as well as a few
// omissions on land. Solve for a correction to the older DEM, with live
// data held fixed. The weak zero prior damps offsets inside large holes.
void complete(const Field &prior, Field &data) {
    std::vector<int> holes;
    for (int p = 0; p < count; p++) {
        if (!(data[p] >= -20 && data[p] <= 2500)) {
            throw std::runtime_error("Invalid NDH height");
        }
        if (data[p] == 0.f && prior[p] > 2.f) {
            holes.push_back(p);
            data[p] = prior[p];
        }
    }
    for (int it = 0; it < 96; it++) {
        float change = 0.f;
        for (int p : holes) {
            int n = 0;
            float sum = 0.f;
            neighbors(p, [&](int k) {
                sum += data[k] - prior[k];
                n++;
            });
            float h = prior[p] + sum / (n + .0625f);
            change = std::max(change, std::abs(h - data[p]));
            data[p] = h;
        }
        if (change < .001f) {
            break;
        }
    }
    printf("Fallback %zu inland samples in ©Kartverket terrain\n", holes.size());
}

struct Shore {
    const Field &prior;
    Field &source;
    std::vector<uint8_t> seen = std::vector<uint8_t>(count);
    std::vector<uint8_t> inside = std::vector<uint8_t>(count);

    // Queue writes until detection is complete. A second lake cannot
    // change the input to the first, nor can a grade overwrite a lake.
    struct Edit {
        int p;
        float z;
    };

    std::vector<Edit> changes;
    std::vector<uint8_t> distance = std::vector<uint8_t>(count, 255);
    std::vector<int> region, body, buffer;
    std::vector<float> sample;
    size_t accepted = 0, cells = 0, removed = 0, added = 0;

    static float quantile(std::vector<float> &v, float p) {
        auto k = v.begin() + int((v.size() - 1) * p);
        std::nth_element(v.begin(), k, v.end());
        return *k;
    }

    bool flat(int i) const {
        return std::abs(prior[i] - prior[i - 1]) <= .04f &&
               std::abs(prior[i] - prior[i + 1]) <= .04f &&
               std::abs(prior[i] - prior[i - N]) <= .04f &&
               std::abs(prior[i] - prior[i + N]) <= .04f;
    }

    void grade(int p, int layer, float height) {
        if (layer >= distance[p]) {
            return;
        }
        distance[p] = uint8_t(layer);
        changes.push_back({p, height});
    }

    void flood(int start) {
        region.clear();
        region.push_back(start);
        seen[start] = 1;
        float z = prior[start];
        int x0 = N, x1 = 0, y0 = N, y1 = 0;
        for (size_t j = 0; j < region.size(); j++) {
            int p = region[j], x = p % N, y = p / N;
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
            y0 = std::min(y0, y);
            y1 = std::max(y1, y);
            neighbors(p, [&](int k) {
                if (!seen[k] && std::abs(prior[k] - z) <= .15f) {
                    seen[k] = 1;
                    region.push_back(k);
                }
            });
        }
        if (region.size() < 64 || x1 - x0 < 4 || y1 - y0 < 4) {
            return;
        }
        sample.clear();
        for (int p : region) {
            sample.push_back(prior[p]);
        }
        z = quantile(sample, .5f);
        const auto level = std::count_if(sample.begin(), sample.end(),
                                         [&](float h) { return std::abs(h - z) < .001f; });
        const bool flattened = size_t(level) * 2 >= sample.size();
        sample.clear();
        for (int p : region) {
            if (std::abs(source[p] - z) > 5.f) {
                continue;
            }
            int n = 0;
            neighbors(p, [&](int k) { n += std::abs(source[p] - source[k]) < .16f; });
            if (n >= 3) {
                sample.push_back(source[p]);
            }
        }
        if (sample.size() < region.size() / 5) {
            return;
        }
        // A gentle slope can pass every local flatness test. Before replacing
        // the region by a level surface, require either a repeated datum in
        // DTM 10 or a common elevation band in the independent NDH samples.
        // The first case also covers mosaics taken at different water levels.
        if (!flattened) {
            const float q1 = quantile(sample, .25f);
            if (quantile(sample, .75f) - q1 > .16f) {
                return;
            }
        }
        float lo = quantile(sample, .015f) - .15f;
        float hi = quantile(sample, .985f) + .15f;
        float shift = z - quantile(sample, .5f);
        for (int p : region) {
            inside[p] = 1;
        }
        body.clear();
        buffer.clear();
        for (int p : region) {
            bool edge = false;
            neighbors(p, [&](int k) { edge |= !inside[k]; });
            if (edge && source[p] > hi + .15f) {
                buffer.push_back(p);
            } else {
                body.push_back(p);
            }
        }
        for (int p : buffer) {
            inside[p] = 0;
        }
        removed += buffer.size();
        size_t first = 0, core = body.size();
        // Grow from level water towards banks in the finer source. Set a
        // spatial limit to avoid following roads and rivers indefinitely.
        for (int layer = 0; layer < 5 && first < body.size(); layer++) {
            size_t end = body.size();
            for (size_t j = first; j < end; j++) {
                neighbors(body[j], [&](int k) {
                    if (inside[k] || source[k] < lo || source[k] > hi) {
                        return;
                    }
                    inside[k] = 1;
                    body.push_back(k);
                });
            }
            first = end;
        }
        added += body.size() - core;
        cells += body.size();
        accepted++;
        if (region.size() > 10000) {
            printf("Water %.3f m · %.4f → %.4f km² · NDH %.3f to %.3f · shift %.3f m\n", z,
                   region.size() * .0001, body.size() * .0001, lo, hi, shift);
        }
        // Blend the vertical reference correction into the bank. Retain
        // local topographic changes instead of smoothing the bank heights.
        for (int p : body) {
            grade(p, 0, z);
        }
        size_t stop = body.size();
        first = 0;
        for (int layer = 1; layer <= 5 && first < stop; layer++) {
            for (size_t j = first; j < stop; j++) {
                neighbors(body[j], [&](int k) {
                    if (inside[k]) {
                        return;
                    }
                    inside[k] = 1;
                    float t = layer / 6.f;
                    grade(k, layer, source[k] + shift * (1.f - t * t * (3.f - 2.f * t)));
                    body.push_back(k);
                });
            }
            first = stop;
            stop = body.size();
        }
        for (int p : body) {
            inside[p] = 0;
        }
    }

    void run() {
        for (int i = N + 1; i < count - N - 1; i++) {
            if (prior[i] <= 2.f || seen[i] || i % N == 0 || i % N == N - 1 || !flat(i)) {
                continue;
            }
            flood(i);
        }
        for (const Edit &edit : changes) {
            source[edit.p] = edit.z;
        }
        printf("%zu reference lakes · %.4f km² · removed %zu and added %zu bank cells\n", accepted,
               cells * .0001, removed, added);
    }
};

// Equal-level connections between two surveyed lake surfaces. The source
// is the N50 river polygon, with the portals checked against DTM 10.
void connectWater(const char *path, Field &surface) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("Missing N50 channel data");
    }
    int total = 0;
    while (input >> std::ws && !input.eof()) {
        int i, j;
        float level;
        if (!(input >> i >> j >> level) || i <= 0 || j <= 0 || i >= N - 1 || j >= N - 1) {
            throw std::runtime_error("Malformed N50 channel data");
        }
        float &elevation = surface[j * N + i];
        float cut = elevation - level;
        if (!(cut > .01f && cut <= 2.f)) {
            throw std::runtime_error("N50 channel differs from the checked terrain");
        }
        elevation = level;
        total++;
    }
    if (!input.eof() || total == 0) {
        throw std::runtime_error("Invalid N50 channel data");
    }
    printf("%d surveyed channel samples\n", total);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 7 && argc != 8) {
        throw std::runtime_error(
            "Expected DTM10.f32 SW.tif SE.tif NW.tif NE.tif result.f32 [links.tsv]");
    }
    TIFFSetWarningHandler(nullptr);
    Field f(count);
    auto prior = readReference(argv[1]);
    for (int q = 0; q < 4; q++) {
        readTile(argv[2 + q], (q % 2) * half, (q / 2) * half, f);
    }
    complete(prior, f);
    Shore correction{prior, f};
    correction.run();
    if (argc == 8) {
        connectWater(argv[7], f);
    }
    save(argv[6], f);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
