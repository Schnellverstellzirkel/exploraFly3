#include "cockpit_faces.cpp"
#include <cstdio>

using namespace fly::wyvern;

namespace {
float read(const Print &p, float x, float y, int channel) {
    auto point = [&](int a, int b) {
        return p.pixels[channel + 4 * (b * Faces::width + a)] / 255.f;
    };
    int a = int(x), b = int(y);
    auto top = std::lerp(point(a, b), point(a + 1, b), x - a);
    auto bottom = std::lerp(point(a, b + 1), point(a + 1, b + 1), x - a);
    return std::lerp(top, bottom, y - b);
}

float rerender(const Print &large, int x, int y, int step, int channel) {
    float sum = 0;
    for (int j = 0; j < step; ++j) {
        for (int i = 0; i < step; ++i) {
            sum += large.pixels[channel + 4 * ((y + j) * Faces::width + x + i)] / 255.f;
        }
    }
    return sum / (step * step);
}

struct Score {
    double squared{}, bias{}, energy{};
    int n{}, wiped{}, core{};

    void add(float value, float target) {
        double d = value - target;
        squared += d * d;
        bias += d;
        energy += target;
        ++n;
        if (target > .50f) {
            ++core;
            wiped += value < .24f;
        }
    }

    void report(const char *id, int power) {
        printf("%s,%i,%d,%.8f,%.8f,%.8f\n", id, power, n, std::sqrt(squared / n), bias / energy,
               double(wiped) / core);
    }
};

struct Histogram {
    struct Cell {
        double sum = 0, squared = 0, count = 0, core = 0;
    };

    Cell bins[1025]{};

    void add(float value, float target) {
        auto &bin = bins[int(value * 1024 + .5f)];
        ++bin.count;
        bin.sum += target;
        bin.squared += target * target;
        bin.core += target > .50f;
    }

    Score score(float gain, float offset) const {
        Score metrics;
        for (int i = 0; i < 1025; ++i) {
            double q = std::clamp(.5 + (i / 1024. - .5) * gain + offset, 0., 1.);
            auto bin = bins[i];
            metrics.squared += bin.squared + q * (bin.count * q - 2 * bin.sum);
            metrics.n += int(bin.count);
            metrics.bias += bin.count * q - bin.sum;
            metrics.energy += bin.sum;
            if (q < .24) {
                metrics.wiped += int(bin.core);
            }
            metrics.core += int(bin.core);
        }
        return metrics;
    }
};
} // namespace

int main() {
    Lettering type;
    Faces atlas(type), high(type);
    high.atlas.resize(4 * 1024 * 1024);
    constexpr float gain[] = {1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f, 3.f};
    constexpr int kernels = sizeof(gain) / sizeof(float);
    Score stats[2][4][kernels + 1];
    static Histogram hist[2][4][2];
    for (int id = 0; id <= undercarriage; ++id) {
        if (id == standby) {
            continue;
        }
        Print original(atlas, type, id), large(high, type, id);
        std::fill(high.atlas.begin(), high.atlas.end(), 0);
        large.figures = atlas.atlas.data();
        large.pixels = high.atlas.data();
        large.scale = 116.f * 4;
        large.side = 1024;
        large.draw(Face(id));
        int ratio = large.side / original.side;
        for (int channel = 0; channel < 2; ++channel) {
            for (int scale = 0; 1 << scale <= ratio; ++scale) {
                auto &scores = stats[id < 8 ? 0 : 1][scale];
                int step = ratio >> scale;
                for (int y = 16; y < 1008; y += 2 * step) {
                    for (int x = 16; x < 1008; x += step) {
                        float target = rerender(large, x, y, step, channel);
                        float value = read(original, (x + step * .5f) / ratio - .5f,
                                           (y + step * .5f) / ratio - .5f, channel);
                        hist[id < 8 ? 0 : 1][scale][id % 2].add(value, target);
                        for (int j = 0; j < kernels; ++j) {
                            scores[j].add(std::clamp(.5f + (value - .5f) * gain[j], 0.f, 1.f),
                                          target);
                        }
                        scores[kernels].add(value * value * (3.f - 2.f * value), target);
                    }
                }
            }
        }
    }
    puts("gain,zoom,n,rms,relativeBias,coreMiss");
    for (int group = 0; group < 2; ++group) {
        printf("%s\n", group ? "small" : "large");
        for (int j = 0; j < 3 + group; ++j) {
            for (int k = 0; k < kernels; ++k) {
                char name[16];
                std::snprintf(name, sizeof(name), "%.2f", gain[k]);
                stats[group][j][k].report(name, 1 << j);
            }
            stats[group][j][kernels].report("smoothstep", 1 << j);
            auto &train = hist[group][j][0], &test = hist[group][j][1];
            for (float g : {1.f, 1.5f, 1.75f, 2.f, 2.25f, 2.5f, 3.f}) {
                float lo = 0.f, hi = .5f * (g - 1);
                for (int step = 0; step < 12; ++step) {
                    float mid = .5f * (lo + hi);
                    if (train.score(g, mid).bias < 0.) {
                        lo = mid;
                    } else {
                        hi = mid;
                    }
                }
                char title[48];
                std::snprintf(title, sizeof(title), "held-%.2f+%.4f", g, .5f * (lo + hi));
                test.score(g, .5f * (lo + hi)).report(title, 1 << j);
            }
        }
    }
}
