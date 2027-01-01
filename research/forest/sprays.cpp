#include "spray.hpp"
#include <cstdio>
#include <span>
using namespace fly;
using namespace fly::branches;
using namespace fly::branches::detail;

// Each insertion makes one spruce needle or a pair with a shared base
// in pine. Exercise all three packed representations of the same twigs.
bool checkStrands(TuftMap &maps, Species species, int variant) {
    Spray sprig, reduced, far;
    sprig.grow(species, variant);
    maps.reduce(sprig, species, reduced, far);
    for (auto *shape : {&sprig, &reduced, &far}) {
        if (shape->vertices.size() > 65535 || shape->indices.empty()) {
            return false;
        }
        for (auto &v : shape->vertices) {
            if (!(std::abs(v.p.x) <= 150. && std::abs(v.p.y) <= 400. / .97 &&
                  std::abs(v.p.z) <= 120. && std::abs(v.side) <= 1. && std::abs(v.along) <= 1. &&
                  std::abs(v.light) * .59 <= 1. && std::abs(length(v.normal) - 1.) < 1.e-9 &&
                  std::abs(v.lift) <= (shape == &sprig ? (species == pine ? 96. : 24.) : 60.))) {
                return false;
            }
            if (shape != &sprig && v.light > 0. && (v.side < 0. || v.along < 0.)) {
                return false;
            }
        }
    }
    unsigned count = 0, step = species == pine ? 6 : 4;
    double sum = 0.;
    for (auto twig : sprig.twigs) {
        if ((twig.end - twig.first) % (step * (species == pine ? 2 : 1))) {
            return false;
        }
        for (size_t j = twig.first; j < twig.end; j += step) {
            auto &a = sprig.vertices[j], &b = sprig.vertices[j + step - 2];
            if (species == pine && count % 2 && norm2(a.p - sprig.vertices[j - step].p) != 0.) {
                return false;
            }
            if (!(a.along == 0. && a.side < b.side && b.side < 0. &&
                  std::abs(length(b.p - a.p) - 80. * b.along) < 1.e-9)) {
                return false;
            }
            sum += length(b.p - a.p);
            ++count;
        }
    }
    if (!count) {
        return false;
    }
    auto model = species == pine ? pineNeedles : spruceNeedles;
    printf("%s %d, %u strands, mean %.3f mm, %zu, %zu and %zu triangles\n",
           species == pine ? "pine" : "spruce", variant, count, sum / count,
           sprig.indices.size() / 3, reduced.indices.size() / 3, far.indices.size() / 3);
    return std::abs(sum / (count * model.length) - 1.) < .1 &&
           far.indices.size() <= 104 * 3 && far.indices.size() < reduced.indices.size() &&
           reduced.indices.size() <= 512 * 3 && sprig.indices.size() > reduced.indices.size();
}

int main() {
    auto trees = fly::branches::build();
    size_t maxSockets = 0;
    for (auto &species : trees.clusters) {
        for (auto span : species) {
            maxSockets = std::max(maxSockets, size_t(span.count));
            for (auto socket : std::span(trees.sockets).subspan(span.start, span.count)) {
                unsigned a = socket.vertex, b = a + socket.count;
                if ((socket.count != 4 && socket.count != 6) || b > trees.vertices.size() ||
                    (socket.tile & 3) >= 2 || socket.tile > 9) {
                    return 1;
                }
                // In a six-vertex conifer the inner pair is the root
                // and tip of the spine used by the GPU for emergence.
                if (socket.tile < 8 && socket.count == 6) {
                    auto uv = [&](unsigned i) { return trees.vertices[a + i].uv; };
                    for (auto j : {0u, 4u}) {
                        unsigned spine = j ? 3 : 2;
                        int u = int(uv(j) & 65535) + int(uv(j + 1) & 65535);
                        if (std::abs(2 * int(uv(spine) & 65535) - u) > 1 ||
                            uv(j) >> 16 != uv(spine) >> 16 || uv(j + 1) >> 16 != uv(spine) >> 16) {
                            return 1;
                        }
                    }
                }
                for (unsigned i = a; i < b; ++i) {
                    auto v = trees.vertices[i];
                    unsigned cell = (v.uv >> 30) * 4 + ((v.uv >> 14) & 3);
                    if (int8_t(v.normalTint >> 24) < 0 || cell != socket.tile) {
                        return 1;
                    }
                }
            }
        }
    }
    printf("%zu terminals, peak %zu per tree\n", trees.sockets.size(), maxSockets);
    if (maxSockets > 4096 || !maxSockets) {
        return 1;
    }

    TuftMap maps;
    for (int k = 0; k < 2; k++) {
        if (!checkStrands(maps, spruce, k) || !checkStrands(maps, pine, k)) {
            return 1;
        }
        Spray s;
        s.birchShoot(k);
        V3 lo{}, hi{};
        double area = 0., face = 0., maxErr = 0.;
        for (auto &v : s.vertices) {
            lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)};
            hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)};
            maxErr = std::max(maxErr, std::abs(length(v.normal) - 1.));
        }
        for (unsigned j = 0; j < s.indices.size(); j += 3) {
            auto a = s.vertices[s.indices[j]], b = s.vertices[s.indices[j + 1]],
                 c = s.vertices[s.indices[j + 2]];
            V3 n = cross(b.p - a.p, c.p - a.p);
            if (!(dot(a.normal + b.normal + c.normal, n) > 1.e-6)) {
                printf("triangle %u wrong way round\n", j / 3);
                return 1;
            }
            if (a.light > 0.) {
                area += length(n) * .5;
                face += std::abs(n.z) * .5;
            }
        }
        printf("%d %zu triangles, leaf area %.1f cm^2, head-on %.1f cm^2, box [%.2f %.2f %.2f] "
               "[%.2f %.2f %.2f], max normal error %.2g\n",
               k, s.indices.size() / 3, area * .01, face * .01, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z,
               maxErr);
        if (maxErr > 1.e-9) {
            return 1;
        }
    }
}
