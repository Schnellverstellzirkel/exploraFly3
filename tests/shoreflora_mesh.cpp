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
    // Every separating axis must use a real ridge shared by two faces.
    for (auto [a, b] : fractureEdges) {
        int adjacent = 0;
        for (int i : fractureCuts[a]) {
            for (int j : fractureCuts[b]) {
                adjacent += i == j;
            }
        }
        if (a >= b || !edges[a][b] || adjacent != 2) {
            throw std::runtime_error("invalid collision edge");
        }
        edges[a][b] = 0;
    }
    unsigned rays = 0, mismatches = 0;
    for (int m = 0; m < shapes; ++m) {
        auto vertex = lib.vertices.data() + m * shapeVertices;
        auto pt = [&](int i) { return position(vertex[lib.indices[i]]); };
        double volume = 0.;
        V3 moment{};
        for (int i = 0; i < shapeIndices; i += 3) {
            auto a = pt(i), b = pt(i + 1), c = pt(i + 2);
            // Independently identify the triangle's supporting face.
            auto face = lib.planes.data() + m * shapePlanes;
            int k = 0;
            auto outward = unit(cross(b - a, c - a));
            for (int j = 1; j < shapePlanes; ++j) {
                if (dot(face[j].xyz() - face[k].xyz(), outward) > 0.) {
                    k = j;
                }
            }
            // The shader receives the first index's flat attribute.
            // Every ridge of this face must name its other support.
            auto neighbours = vertex[lib.indices[i]].neighbours;
            auto &fan = fractureFaces[k];
            if (int(neighbours >> 24) != fan.count) {
                throw std::runtime_error("invalid fan centre");
            }
            for (int j = 0; j < fan.count; ++j) {
                int other = int((neighbours >> (4 * j)) & 15u);
                for (int index : {j, (j + 1) % fan.count}) {
                    auto &cuts = fractureCuts[fan.corner[index]];
                    if (other == k || std::find(cuts.begin(), cuts.end(), other) == cuts.end()) {
                        throw std::runtime_error("missing ridge neighbour");
                    }
                }
            }
            auto plane = face[k];
            for (auto point : {a, b, c}) {
                maxRadius = std::max(maxRadius, length(point));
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
            volume += dot(n, a) / 6.;
            moment += (a + b + c) * (dot(n, a) / 24.);
        }
        if (!(volume > .01 && volume < 1.)) {
            throw std::runtime_error("volume");
        }
        sum += volume;
        // Across every deposit azimuth the centre of mass projects into
        // the embedded cross-section, up to the accepted ground gradient.
        V3 centre = moment / volume;
        for (int i = 0; i < shapePlanes; ++i) {
            auto f = lib.planes[m * shapePlanes + i];
            double margin = f.w - f.x * centre.x - f.y * centre.y;
            if (!(centre.z > 0. && margin > 1.3 * centre.z * std::hypot(f.x, f.y))) {
                throw std::runtime_error("unsupported centre of mass");
            }
        }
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
    if (maxRadius > .76 || largestDeviation > .01) {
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
