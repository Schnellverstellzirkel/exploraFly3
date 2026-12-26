#include "detect.hpp"
#include <cstdio>

namespace {
using namespace treetops;
constexpr int n = source::N, bx = block * 3, by = block * 3, margin = 56;

struct Trial {
    struct Truth {
        float x, y, h, r;
        bool matched{};
    };

    struct Pair {
        int i, j;
        float distance;
    };

    int actual{}, predicted{}, matches{};
    double d{}, r{}, h{}, bias{};

    void add(std::vector<Truth> &real, std::span<const Crown> estimates) {
        actual += int(real.size());
        predicted += int(estimates.size());
        std::vector<Pair> pairs;
        for (int i = 0; i < int(real.size()); ++i) {
            auto t = real[i];
            for (int j = 0; j < int(estimates.size()); ++j) {
                Crown c = estimates[j];
                float dist = std::hypot((c.x + .5f) / 16 - t.x, (c.y + .5f) / 16 - t.y);
                if (dist <= 1.25f) {
                    pairs.push_back({i, j, dist});
                }
            }
        }
        std::sort(pairs.begin(), pairs.end(),
                  [](auto a, auto b) { return a.distance < b.distance; });
        std::vector<bool> used(estimates.size());
        for (auto pair : pairs) {
            auto &t = real[pair.i];
            auto c = estimates[pair.j];
            if (t.matched || used[pair.j]) {
                continue;
            }
            t.matched = used[pair.j] = true;
            ++matches;
            d += pair.distance;
            r += std::abs(t.r - c.radius / 32.f);
            h += std::abs(t.h - c.height / 6.f);
            bias += c.height / 6.f - t.h;
        }
    }

    void report(const char *label) {
        printf("%18s truth %5d inferred %5d paired %5d precision %.3f recall %.3f · MAE xy %.3f h "
               "%.3f r %.3f · h bias %+.3f\n",
               label, actual, predicted, matches, double(matches) / predicted,
               double(matches) / actual, d / matches, h / matches, r / matches, bias / matches);
    }
};

auto patch(Input &data, float grade, int shape) {
    auto ground = [&](float x, float y) {
        return 350 + grade * (.8f * (x - bx - 128) + .6f * (y - by - 128));
    };
    for (int y = by - margin; y < by + block + margin; y++) {
        for (int x = bx - margin; x < bx + block + margin; x++) {
            int id = x + n * y;
            data.map.ground[id] = ground(x + .5f, y + .5f);
            data.map.cover[id] = 0;
            int k = (x + west) / 10 + 2048 + ((y + south) / 10 + 2048) * n;
            data.colour.cells[1][k] = 0xd0;
            data.field.values[k] = uint16_t(std::lround(
                (ground((x + west) / 10 * 10 - west, (y + south) / 10 * 10 - south) - sea + 128) *
                16));
        }
    }
    std::vector<Trial::Truth> real;
    for (int j = 0; j < 12; j++) {
        for (int i = 0; i < 12; i++) {
            float x = bx + 18 + i * 20 + std::fmod(.14159f * (i + 13 * j), 1.f),
                  y = by + 18 + j * 20 + std::fmod(.71828f * (j + 17 * i), 1.f);
            float h = 6 + 5 * (i % 4), r = (.72f + .09f * h) * (.9f + .2f * (j % 3));
            if (shape == 0) {
                // Deliberately non-botanical points, small flat roofs,
                // and pixels where there is no green spectral support.
                if (i % 3 == 0) {
                    data.map.cover[int(x) + n * int(y)] = h;
                } else {
                    for (int v = int(y) - 5; v <= int(y) + 5; v++) {
                        for (int u = int(x) - 5; u <= int(x) + 5; u++) {
                            data.map.cover[u + n * v] =
                                std::max(0.f, ground(x, y) + h - ground(u + .5f, v + .5f));
                            if (i % 3 == 1) {
                                data.colour.cells[1][(u + west) / 10 + 2048 +
                                                     ((v + south) / 10 + 2048) * n] = 0;
                            }
                        }
                    }
                }
                continue;
            }
            real.push_back({x, y, h, r});
            for (int v = int(y) - 5; v <= int(y) + 5; v++) {
                for (int u = int(x) - 5; u <= int(x) + 5; u++) {
                    float s = std::hypot(x - u - .5f, y - v - .5f) / r;
                    if (s > 1) {
                        continue;
                    }
                    float profile = shape == 1 ? s : s * s;
                    float surface = ground(x, y) + h * (1 - .5f * profile);
                    data.map.cover[u + n * v] = std::max(0.f, surface - ground(u + .5f, v + .5f));
                }
            }
        }
    }
    return real;
}
} // namespace

int main() try {
    TIFFSetWarningHandler(nullptr);
    Input data;
    for (auto method :
         {Method::fixed, Method::adaptive, Method::segmented, Method::variable, Method::envelope}) {
        int artefacts = 0;
        printf("method %d\n", int(method));
        for (int shape = 0; shape <= 2; shape++) {
            Trial all;
            for (float grade : {0.f, .5f, 1.f, 1.4f}) {
                auto truth = patch(data, grade, shape);
                auto peaks = detect(data, bx, by, method);
                if (shape) {
                    all.add(truth, peaks);
                } else {
                    artefacts += int(peaks.size());
                }
            }
            if (shape) {
                all.report(shape == 1 ? "cone" : "paraboloid");
            } else {
                printf("artefacts %d from 576 nuisance objects\n", artefacts);
            }
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
