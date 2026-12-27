// Measure the silhouette of an actual conifer shoot without choosing a
// texture resolution. Input is a pair of triangulated OBJ files in mm.
#include "space.hpp"
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace fly;

namespace {
struct Shoot {
    struct Triangle {
        uint32_t i[3];
    };

    std::vector<V3> v;
    std::vector<Triangle> t;

    explicit Shoot(const std::string &filename) {
        std::ifstream input(filename);
        if (!input) {
            throw std::runtime_error("Can't open " + filename);
        }
        std::string line;
        while (std::getline(input, line)) {
            if (line.size() < 3 || line[1] != ' ') {
                continue;
            }
            const char *p = line.data() + 2, *end = line.data() + line.size();
            auto number = [&](auto &value) {
                while (p != end && (*p == ' ' || *p == '\t')) {
                    ++p;
                }
                auto result = std::from_chars(p, end, value);
                if (result.ec != std::errc{}) {
                    throw std::runtime_error("Unexpected sample format in " + filename);
                }
                p = result.ptr;
            };
            if (line[0] == 'v') {
                V3 point;
                number(point.x);
                number(point.y);
                number(point.z);
                v.push_back(point);
            } else if (line[0] == 'f') {
                Triangle face;
                for (uint32_t &i : face.i) {
                    number(i);
                    if (!i || i > v.size()) {
                        throw std::runtime_error("Bad face");
                    }
                    --i;
                    while (p != end && *p != ' ' && *p != '\t') {
                        ++p;
                    }
                }
                t.push_back(face);
            }
        }
        if (v.empty() || t.empty()) {
            throw std::runtime_error("Missing surface in " + filename);
        }
    }

    V3 axis() const {
        V3 mean{};
        for (auto p : v) {
            mean += p;
        }
        mean = mean / double(v.size());
        V3 row[3]{};
        for (auto p : v) {
            p -= mean;
            row[0] += p * p.x;
            row[1] += p * p.y;
            row[2] += p * p.z;
        }
        V3 dir = unit(V3{1., 1., 1.});
        for (int i = 0; i < 20; ++i) {
            dir = unit(dir.x * row[0] + dir.y * row[1] + dir.z * row[2]);
        }
        return dir;
    }

    void rotate(V3 axis) {
        V3 side = unit(cross(axis, std::abs(axis.z) > .85 ? north : zenith));
        V3 up = cross(axis, side);
        for (auto &p : v) {
            p = {dot(p, side), dot(p, up), dot(p, axis)};
        }
    }
};

// Intersect the actual triangles with a comb of planes across the central
// part of the shoot. Project each of the resulting closed contours as
// intervals. Union all the intervals before measuring intercepted light.
constexpr int azimuths = 12, sections = 173;

struct Segment {
    V3 a, b;
};

struct Comb {
    double first, step;
    std::vector<Segment> plane[sections];

    void include(const Shoot &mesh) {
        for (auto face : mesh.t) {
            V3 a = mesh.v[face.i[0]], b = mesh.v[face.i[1]], c = mesh.v[face.i[2]];
            if (a.z > b.z) {
                std::swap(a, b);
            }
            if (b.z > c.z) {
                std::swap(b, c);
            }
            if (a.z > b.z) {
                std::swap(a, b);
            }
            const int j0 = std::max(0, int(std::ceil((a.z - first) / step)));
            for (int j = j0; j < sections; ++j) {
                double z = first + j * step;
                if (z >= c.z) {
                    break;
                }
                auto at = [z](V3 p, V3 q) { return p + (q - p) * ((z - p.z) / (q.z - p.z)); };
                plane[j].push_back({at(a, c), z < b.z ? at(a, b) : at(b, c)});
            }
        }
    }

    void measure(const std::string &id) const {
        std::vector<std::pair<double, double>> line;
        for (int j = 0; j < azimuths; ++j) {
            double angle = pi * j / azimuths;
            V3 d{std::cos(angle), std::sin(angle)};
            double span = 0, cover = 0, pieces = 0, spacing = 0, volume = 0;
            for (auto &crossing : plane) {
                line.clear();
                for (auto [p, q] : crossing) {
                    double x = dot(d, p), y = dot(d, q);
                    line.emplace_back(std::min(x, y), std::max(x, y));
                }
                if (line.empty()) {
                    continue;
                }
                std::sort(line.begin(), line.end());
                double a = line.front().first, b = a;
                auto seal = [&] {
                    cover += b - a;
                    if (b - a > .05) {
                        ++pieces;
                    }
                    volume += (b - a) * (b - a);
                };
                for (auto [x, y] : line) {
                    if (x > b + 1.e-6) {
                        seal();
                        if (x - b > .05) {
                            spacing += x - b;
                        }
                        a = x;
                    }
                    b = std::max(b, y);
                }
                seal();
                span += b - line.front().first;
            }
            printf("%s %d %.4f %.4f %.4f %.4f %.4f %.4f\n", id.c_str(), j, step * sections,
                   span / sections, cover / sections, pieces / sections, spacing / sections,
                   volume / cover);
        }
    }
};

void measure(std::string path) {
    std::string id = path.substr(path.find_last_of('/') + 1);
    Shoot twig(path + "/" + id + "_twig.obj"), leaves(path + "/" + id + "_needles.obj");
    V3 axis = twig.axis();
    twig.rotate(axis);
    leaves.rotate(axis);
    double lo = twig.v.front().z, hi = lo;
    for (auto p : twig.v) {
        lo = std::min(lo, p.z);
        hi = std::max(hi, p.z);
    }
    double step = .66 * (hi - lo) / sections;
    Comb c{lo + .17 * (hi - lo) + .5 * step, step, {}};
    c.include(twig);
    c.include(leaves);
    c.measure(id);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("shoots PATH/3D_models/ID [...]");
    }
    for (int i = 1; i < argc; ++i) {
        measure(argv[i]);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
