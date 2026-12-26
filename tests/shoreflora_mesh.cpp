#include "shoreflora_mesh.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace fly::shore;

namespace {
double decode(uint32_t code) {
    return int16_t(code & 65535) / 32767.;
}

V3 position(const ShapeVertex &v) {
    return {decode(v.xy), decode(v.xy >> 16), decode(v.zWidth)};
}

bool triangleHit(V3 p, V3 dir, V3 a, V3 b, V3 c) {
    auto e = b - a, f = c - a;
    auto q = cross(dir, f);
    double det = dot(e, q);
    if (std::abs(det) < 1.e-12) {
        return false;
    }
    double u = dot(p - a, q) / det;
    if (u < 0. || u > 1.) {
        return false;
    }
    auto r = cross(p - a, e);
    double v = dot(dir, r) / det;
    if (v < 0. || u + v > 1.) {
        return false;
    }
    double t = dot(f, r) / det;
    return t > 0. && t < 1.98;
}

bool inside(const F4 *planes, V3 p, V3 dir) {
    double enter = 0., leave = 1.98;
    for (int i = 0; i < shapePlanes; ++i) {
        auto plane = planes[i];
        double cosine = dot(plane.xyz(), dir);
        double t = (plane.w - dot(plane.xyz(), p)) / std::max(.00001, std::abs(cosine));
        if (cosine >= 0.) {
            leave = std::min(leave, t);
        } else {
            enter = std::max(enter, -t);
        }
    }
    return leave > enter;
}
} // namespace

int main() try {
    auto start = std::chrono::steady_clock::now();
    auto lib = fractures();
    auto elapsed = std::chrono::steady_clock::now() - start;
    double sum = 0., minArea = 100., maxRadius = 0., largestDeviation = 0.;
    int edges[shapeVertices][shapeVertices]{};
    for (int i = 0; i < shapeIndices; i += 3) {
        for (int j = 0; j < 3; ++j) {
            auto a = lib.indices[i + j], b = lib.indices[i + (j + 1) % 3];
            if (a >= shapeVertices || b >= shapeVertices || a == b || edges[a][b]++ != 0) {
                throw std::runtime_error("invalid half-edge");
            }
        }
    }
    int edgeCount = 0;
    for (int i = 0; i < shapeVertices; ++i) {
        for (int j = 0; j < shapeVertices; ++j) {
            if (edges[i][j] != edges[j][i]) {
                throw std::runtime_error("open hull");
            }
            edgeCount += edges[i][j];
        }
    }
    if (shapeVertices - edgeCount / 2 + shapeIndices / 3 != 2) {
        throw std::runtime_error("bad Euler characteristic");
    }
    unsigned rays = 0, mismatches = 0;
    for (int m = 0; m < shapes; ++m) {
        auto vertex = lib.vertices.data() + m * shapeVertices;
        auto pt = [&](int i) { return position(vertex[lib.indices[i]]); };
        double volume = 0.;
        for (int i = 0; i < shapeIndices; i += 3) {
            auto a = pt(i), b = pt(i + 1), c = pt(i + 2);
            int k = i < 108 ? i / 18 : 6 + (i - 108) / 3;
            auto plane = lib.planes[m * shapePlanes + k];
            for (auto point : {a, b, c}) {
                if (std::abs(dot(point, plane.xyz()) - plane.w) > .00004) {
                    throw std::runtime_error("shadow support mismatch");
                }
            }
            auto n = cross(b - a, c - a);
            auto area = .5 * length(n);
            if (area < 1e-7 || dot(n, a) < 0.) {
                std::fprintf(stderr, "shape %d triangle %d area=%g sign=%g\n", m, i / 3, area,
                             dot(n, a));
                throw std::runtime_error("inverted triangle or unsupported root");
            }
            for (int j = 0; j < shapeVertices; ++j) {
                largestDeviation =
                    std::max(largestDeviation, dot(unit(n), position(vertex[j]) - a));
            }
            minArea = std::min(minArea, area);
            maxRadius = std::max(maxRadius, length(a));
            volume += dot(n, a) / 6.;
        }
        if (!(volume > .01 && volume < 1.)) {
            throw std::runtime_error("volume");
        }
        sum += volume;
        // Compare the shader's clipped forward interval before softening
        // with independent ray tests against the quantized triangle mesh.
        for (int i = 0; i < 1024; ++i) {
            double azimuth = i * 2.39996323;
            auto dir = unit({std::cos(azimuth), std::sin(azimuth), .03 + (i % 103) * .02});
            V3 p{((i % 32) + .5) / 16. - 1., ((i / 32) + .5) / 16. - 1., .04 * std::sin(i * .779)};
            bool hit = false;
            for (int j = 0; j < shapeIndices && !hit; j += 3) {
                hit = triangleHit(p, dir, pt(j), pt(j + 1), pt(j + 2));
            }
            ++rays;
            mismatches += hit != inside(lib.planes.data() + m * shapePlanes, p, dir);
        }
    }
    printf("%d watertight variants, %d triangles, %zu bytes, startup %.3fms, mean volume %.4f, "
           "smallest area %.6f, maximum radius %.5f, support-plane error %.6g\n",
           shapes, shapeIndices / 3, sizeof lib,
           std::chrono::duration<double, std::milli>(elapsed).count(), sum / shapes, minArea,
           maxRadius, largestDeviation);
    if (maxRadius > 1. || largestDeviation > .01) {
        throw std::runtime_error("invalid support");
    }
    printf("%u quantized silhouette mismatches in %u rays\n", mismatches, rays);
    if (mismatches > 5) {
        throw std::runtime_error("shadow projection");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
