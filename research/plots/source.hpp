#pragma once
#include "../../tools/survey-input.hpp"
#include <fstream>
#include "villages_data.hpp"
#include <filesystem>
#include <span>

namespace farm {
using source::N;
constexpr int side = (N + 9) / 10;
constexpr int originX = source::lidarX - source::oldX;
constexpr int originY = source::lidarY - source::oldY;

struct Bands {
    uint16_t red, green, blue, nir;

    float growth() const { return source::index2(nir, red); }
};

enum class Date { june6, july1, july26 };

struct Spectrum {
    std::vector<Bands> cells;

    Spectrum(Date date = Date::july26, bool visible = false) : cells(side * side) {
        constexpr std::array scene{"S2A_32VLP_20180606_1_L2A-", "S2B_32VLP_20180701_1_L2A-",
                                   "S2A_32VLP_20180726_1_L2A-"};
        const bool current = date == Date::july26;
        auto read = [&](std::string band, uint16_t Bands::*channel) {
            std::string name = scene[int(date)] + band + ".tif";
            std::string path = ".cache/plots/" + name;
            if (!std::filesystem::exists(path)) {
                path = ".cache/sentinel/" + name;
            }
            int x0 = (source::lidarX - 300000) / 10;
            int y1 = (6900000 - source::lidarY) / 10;
            source::tile<uint16_t>(path, 10980, 1024, x0, y1 - side, x0 + side, y1,
                                   [&](int x, int y, const uint16_t *row, int n) {
                                       for (int i = 0; i < n; ++i) {
                                           cells[(y1 - 1 - y) * side + x + i - x0].*channel =
                                               row[i];
                                       }
                                   });
        };
        if (current || visible) {
            read("B02", &Bands::blue);
            read("B03", &Bands::green);
        }
        read("B04", &Bands::red);
        read("B08", &Bands::nir);
    }

    const Bands &at(int x, int y) const { return cells[(y / 10) * side + x / 10]; }
};

template <typename T> using Map = std::vector<T>;

inline Map<uint16_t> readContours(const char *path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error(std::string("Can't open ") + path);
    }
    Map<uint16_t> cells(N * N, 0);
    // Intersect all rings of a face at each northing through a sample centre.
    // Upper ends are excluded to avoid counting the same vertex twice.
    std::vector<std::vector<double>> lines(N);
    int last = 0;
    auto finish = [&]() {
        for (int j = 0; j < N; ++j) {
            auto &cuts = lines[j];
            if (cuts.empty()) {
                continue;
            }
            if (cuts.size() % 2) {
                throw std::runtime_error("Unpaired scanline crossing");
            }
            std::sort(cuts.begin(), cuts.end());
            auto col = [](double x) { return std::clamp(int(std::ceil(x / 100. - .5)), 0, N); };
            for (size_t k = 0; k < cuts.size(); k += 2) {
                std::fill(cells.begin() + N * j + col(cuts[k]),
                          cells.begin() + N * j + col(cuts[k + 1]), last);
            }
            cuts.clear();
        }
    };
    int id, x, y, u, v;
    while (in >> id >> x >> y >> u >> v) {
        if (id <= 0 || id > 65535) {
            throw std::runtime_error("Unexpected face ID");
        }
        if (id != last) {
            finish();
            last = id;
        }
        if (y > v) {
            std::swap(y, v);
            std::swap(x, u);
        }
        for (int j = std::max(0, int(std::ceil(y / 100. - .5))); j < N && 100 * j + 50 < v; ++j) {
            lines[j].push_back(x + double(100 * j + 50 - y) * (u - x) / (v - y));
        }
    }
    if (!last || !in.eof()) {
        throw std::runtime_error("Malformed contours");
    }
    finish();
    return cells;
}

inline void cutRoads(Map<uint16_t> &cells, const char *path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error(std::string("Can't open ") + path);
    }
    std::string type;
    double x, y, u, v, w;
    while (file >> x >> y >> u >> v >> w >> type) {
        x -= originX;
        y -= originY;
        u -= originX;
        v -= originY;
        if (type == "trail") {
            continue;
        }
        double radius = w * .5, dx = u - x, dy = v - y, len = dx * dx + dy * dy;
        int x0 = std::max(0, int(std::floor(std::min(x, u) - radius)));
        int x1 = std::min(N, int(std::ceil(std::max(x, u) + radius)));
        if (x1 <= x0 || len < .0001) {
            continue;
        }
        int y0 = std::max(0, int(std::floor(std::min(y, v) - radius)));
        int y1 = std::min(N, int(std::ceil(std::max(y, v) + radius)));
        for (int j = y0; j < y1; ++j) {
            for (int i = x0; i < x1; ++i) {
                double a = i + .5 - x, b = j + .5 - y,
                       t = std::clamp((a * dx + b * dy) / len, 0., 1.);
                a -= t * dx;
                b -= t * dy;
                if (a * a + b * b <= radius * radius) {
                    cells[j * N + i] = 0;
                }
            }
        }
    }
    if (!file.eof()) {
        throw std::runtime_error("Malformed roads");
    }
}

inline void cutBuildings(Map<uint16_t> &cells, const char *path) {
    std::ifstream file(path, std::ios::binary);
    fly::village::Header h{};
    if (!file.read(reinterpret_cast<char *>(&h), sizeof h) ||
        h.magic != fly::village::Header{}.magic || h.region != 1 || h.count < 1 ||
        h.count > 100000) {
        throw std::runtime_error(std::string("Invalid village ") + path);
    }
    for (unsigned b = 0; b < h.count; b++) {
        fly::village::Roof roof{};
        if (!file.read(reinterpret_cast<char *>(&roof), sizeof roof) || !roof.valid()) {
            throw std::runtime_error("Bad building footprint");
        }
        double x = roof.east / 64. - originX, y = roof.north / 64. - originY;
        double l = roof.length * .125 + 1., w = roof.width * .125 + 1.;
        double angle = roof.turn * (6.283185307179586 / 65536.);
        double c = std::cos(angle), s = std::sin(angle), radius = std::hypot(l, w);
        for (int j = std::max(0, int(y - radius)); j < std::min(N, int(y + radius + 1)); ++j) {
            for (int i = std::max(0, int(x - radius)); i < std::min(N, int(x + radius + 1)); ++i) {
                double a = i + .5 - x, beta = j + .5 - y;
                if (std::abs(a * c + beta * s) <= l && std::abs(beta * c - a * s) <= w) {
                    cells[j * N + i] = 0;
                }
            }
        }
    }
}

} // namespace farm
