#include "branches.hpp"
#include "space.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace fly;
using namespace fly::branches;

namespace {
double snorm(uint32_t x, int w) {
    int m = 1 << (w - 1);
    return (int(x & (2 * m - 1)) - ((x & m) ? 2 * m : 0)) / double(m - 1);
}

V3 pos(Vertex v) {
    return {1.5 * snorm(v.xy, 16), 1.5 * snorm(v.xy >> 16, 16), 1.125 * snorm(v.heightLight, 16)};
}

V3 normal(Vertex v) {
    return {snorm(v.normalTint, 8), snorm(v.normalTint >> 8, 8), snorm(v.normalTint >> 16, 8)};
}

double tint(Vertex v) {
    return snorm(v.normalTint >> 24, 8);
}

int tile(Vertex v) {
    return int(v.uv >> 30) * 4 + int((v.uv >> 14) & 3);
}

struct Mip {
    const uint8_t *bytes;
    int width;

    double sample(double u, double v) const {
        u = u * width - .5;
        v = v * width - .5;
        int x = int(u), y = int(v);
        double tx = u - x, ty = v - y;
        auto alpha = [&](int i, int j) { return bytes[((y + j) * width + x + i) * 4 + 3] / 255.; };
        return std::lerp(std::lerp(alpha(0, 0), alpha(1, 0), tx),
                         std::lerp(alpha(0, 1), alpha(1, 1), tx), ty);
    }
};

bool coverage(const Library &lib) {
    Mip mips[Library::mips]{};
    size_t off = 0;
    for (int k = 0; k < lib.mips; ++k) {
        int width = lib.width >> k;
        mips[k] = {lib.atlas.data() + off, width};
        off += 4 * width * width;
    }
    if (off != lib.atlas.size()) {
        return false;
    }
    double worst = 0.;
    for (int tileIndex = 0; tileIndex < 12; ++tileIndex) {
        int results[2 * Library::mips]{};
        constexpr int n = 151;
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                double u = (tileIndex % 4 + .0625 + .875 * (x + .5) / n) * .25;
                double v = (tileIndex / 4 + .0625 + .875 * (y + .5) / n) * .25;
                double prev = 0.;
                for (int k = 0; k < lib.mips; ++k) {
                    double a = mips[k].sample(u, v);
                    results[k * 2] += (a >= .5);
                    if (k) {
                        results[2 * k - 1] += (prev + a >= 1.);
                    }
                    prev = a;
                }
            }
        }
        printf("mask %2d", tileIndex);
        for (int i = 0; i < 2 * Library::mips - 1; ++i) {
            printf(" %.3f", results[i] / double(n * n));
            worst = std::max(worst, std::abs(results[i] - results[0]) / double(n * n));
        }
        printf("\n");
        double initial = results[0] / double(n * n);
        if (initial < .11 || initial > .75) {
            return false;
        }
    }
    printf("Worst bilinear/trilinear coverage change %.2f pp\n", 100 * worst);
    return worst < .025;
}

bool geometry(const Library &lib) {
    int degenerate = 0;
    uint32_t firstIndex = 0, firstVertex = 0;
    double maxR = 0., maxZ = 0.;
    for (int s = 0; s < speciesCount; ++s) {
        for (int v = 0; v < variants; ++v) {
            printf("s%d v%d", s, v);
            for (int l = 0; l < levels; ++l) {
                auto d = lib.draw[s][v][l];
                if (d.firstIndex != firstIndex || d.firstVertex != firstVertex ||
                    d.indexCount % 3 != 0 || d.firstIndex + d.indexCount > lib.indices.size()) {
                    return false;
                }
                uint32_t end = d.firstIndex + d.indexCount;
                uint32_t vertexEnd = firstVertex;
                int leaf = 0;
                double minZ = 2., top = -1., avg = 0.;
                for (uint32_t i = firstIndex; i < end; i += 3) {
                    Vertex p[3];
                    for (int j = 0; j < 3; ++j) {
                        auto index = firstVertex + lib.indices[i + j];
                        vertexEnd = std::max(vertexEnd, index + 1);
                        if (index >= lib.vertices.size()) {
                            return false;
                        }
                        p[j] = lib.vertices[index];
                        if (tile(p[0]) != tile(p[j]) || tint(p[0]) * tint(p[j]) <= 0.) {
                            return false;
                        }
                    }
                    V3 a = pos(p[0]), b = pos(p[1]), c = pos(p[2]);
                    if (norm2(cross(b - a, c - a)) < 1e-25) {
                        ++degenerate;
                    }
                }
                for (uint32_t i = firstVertex; i < vertexEnd; ++i) {
                    auto p = lib.vertices[i];
                    auto q = pos(p);
                    // Half-texel guard at the coarsest 8x8 tile. Allow
                    // for one 16-bit UV quantization step.
                    for (uint32_t t : {p.uv & 65535u, p.uv >> 16}) {
                        double rel = t * (4. / 65535.);
                        double uv = rel - std::floor(rel);
                        if (uv < .0624 || uv > .9376) {
                            return false;
                        }
                    }
                    maxR = std::max(maxR, std::hypot(q.x, q.y));
                    minZ = std::min(minZ, q.z);
                    top = std::max(top, q.z);
                    if (std::abs(length(normal(p)) - 1.) > .009) {
                        return false;
                    }
                    if (tint(p) < 0.) {
                        if (tile(p) != 12 + s) {
                            return false;
                        }
                    } else {
                        if (tile(p) / 4 != s) {
                            return false;
                        }
                        ++leaf;
                        avg += ((p.heightLight >> 16) & 255) / 255.;
                    }
                }
                maxZ = std::max(maxZ, top);
                printf(" %5ut %5uv %3.2f sky h%.3f", d.indexCount / 3, vertexEnd - firstVertex,
                       avg / leaf, top);
                constexpr uint32_t budget[]{15000, 1600, 225};
                if (!leaf || top < .974 || top > 1.10 || minZ < -.05 || minZ > -.035 ||
                    d.indexCount > 3 * budget[l]) {
                    return false;
                }
                firstVertex = vertexEnd;
                firstIndex = end;
            }
            puts("");
        }
    }
    printf("Degenerate triangles %d, max radius %.4f, max height %.4f\n", degenerate, maxR, maxZ);
    return !degenerate && maxR < 1.50 && firstVertex == lib.vertices.size() &&
           firstIndex == lib.indices.size();
}
} // namespace

int main(int argc, char **argv) {
    int n = argc > 1 ? std::max(1, atoi(argv[1])) : 1;
    std::vector<double> times;
    Library lib;
    for (int i = 0; i < n; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        auto sample = build(argc > 2 && !strcmp(argv[2], "hill-country") ? Habitat::hillCountry
                                                                         : Habitat::boreal);
        auto t1 = std::chrono::steady_clock::now();
        times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        if (i == 0) {
            lib = std::move(sample);
            continue;
        }
        if (sample.vertices.size() != lib.vertices.size() || sample.indices != lib.indices ||
            sample.atlas != lib.atlas ||
            memcmp(sample.vertices.data(), lib.vertices.data(),
                   lib.vertices.size() * sizeof(Vertex))) {
            return 1;
        }
    }
    std::sort(times.begin(), times.end());
    printf("Build n=%d p50 %.2f p95 %.2f p99 %.2f ms\n", n, times[n / 2], times[int(.95 * n)],
           times[int(.99 * n)]);
    printf("Bytes vertices %zu indices %zu atlas %zu, triangles %zu\n",
           lib.vertices.size() * sizeof(Vertex), lib.indices.size() * 2, lib.atlas.size(),
           lib.indices.size() / 3);
    return geometry(lib) && coverage(lib) ? 0 : 2;
}
