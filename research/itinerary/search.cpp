// Offline survey of possible level, constant-bank game starts.
// Use the 240 Hz verifier on the finalists. There is no runtime guidance.
#include "flight.hpp"
#include "wind.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <vector>
using namespace fly;

namespace {
// Threshold the survey, then compute the truncated 8-neighbour distance
// transform. Units are 10 m squares. The outer border is also an obstacle.
struct Width {
    std::vector<uint8_t> d;
    static constexpr int n = gridSide;

    explicit Width(const Terrain &f, double level) : d(gridArea) {
        for (int j = 1; j < n - 1; ++j) {
            for (int x = 1; x < n - 1; ++x) {
                int i = j * n + x;
                if (altitude(f.values[i]) < level) {
                    d[i] = std::min(120,
                                    1 + std::min({d[i - 1], d[i - n - 1], d[i - n], d[i - n + 1]}));
                }
            }
        }
        for (int j = n - 2; j > 0; --j) {
            for (int x = n - 2; x > 0; --x) {
                int i = j * n + x;
                d[i] = std::min(int(d[i]),
                                1 + std::min({d[i + 1], d[i + n + 1], d[i + n], d[i + n - 1]}));
            }
        }
    }

    int at(double x, double y) const {
        int i = int((x + regionWidth / 2) / gridStep + .5);
        int j = int((y + regionWidth / 2) / gridStep + .5);
        return (unsigned(i) < n && unsigned(j) < n) ? d[j * n + i] : 0;
    }
};

struct Candidate {
    double x{}, y{}, heading{}, bank{};
    int width{};
    double mean{};
};

bool better(Candidate a, Candidate b) {
    return a.width > b.width || (a.width == b.width && a.mean > b.mean);
}

// Each pass searches 13 x 13 starts, 17 headings and 21 banks. Reuse
// the whole displaced arc at all origins and both ends of the wind range.
Candidate refine(const Terrain &field, const Width &width, Candidate c, double height, int seconds,
                 double spacing, double angle) {
    struct Origin {
        Point p;
        V3 drift;
    };

    std::vector<Origin> origins;
    Wind w;
    w.turbulence = 0;
    for (int i = -6; i <= 6; ++i) {
        for (int j = -6; j <= 6; ++j) {
            Point p{c.x + i * spacing, c.y + j * spacing, height};
            if (width.at(p.x, p.y) >= 1) {
                origins.push_back({p, 1.35 * w.sample(field, p, 0.)});
            }
        }
    }
    Candidate best{};
    std::vector<V3> path(seconds * 2 + 1);
    for (int ia = -8; ia <= 8; ++ia) {
        for (int ib = -10; ib <= 10; ++ib) {
            double heading = c.heading + ia * angle, bank = c.bank + ib * angle * .5;
            if (std::abs(bank) > 45.) {
                continue;
            }
            const double yaw = gravity * std::tan(rad(bank)) / Trim::cruiseSpeed;
            for (int k = 1; k <= seconds * 2; ++k) {
                path[k] = path[k - 1] + orientation(rad(heading) + yaw * (k - .5) * .5).forward *
                                            (.5 * Trim::cruiseSpeed);
            }
            for (auto [p, drift] : origins) {
                int safe = 120;
                double sum = 0.;
                for (int k = 0; k <= seconds * 2; ++k) {
                    Point q = p + path[k], r = q + drift * (.5 * k);
                    int m = std::min(width.at(q.x, q.y), width.at(r.x, r.y));
                    safe = std::min(m, safe);
                    if (safe < best.width || !safe) {
                        break;
                    }
                    sum += m;
                }
                Candidate next{p.x, p.y, heading, bank, safe, sum / (seconds * 2 + 1)};
                if (safe && better(next, best)) {
                    best = next;
                }
            }
        }
    }
    return best;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::runtime_error("Need a single game terrain .efh");
    }
    Terrain field;
    field.load({argv + 1, 1}, 1);
    Candidate c;
    double height, clearance;
    std::optional<Width> widths;
    double threshold{};
    int seconds;
    while (std::scanf("%lf%lf%lf%lf%lf%lf%d", &c.x, &c.y, &height, &c.heading, &c.bank, &clearance,
                      &seconds) == 7) {
        if (!(height > clearance && clearance >= 0 && height < 4000 && seconds >= 1 &&
              seconds <= 180 && std::abs(c.x) <= regionWidth / 2 &&
              std::abs(c.y) <= regionWidth / 2 && std::abs(c.heading) <= 360. &&
              std::abs(c.bank) <= 45.)) {
            throw std::runtime_error("Expected x y altitude heading bank clearance seconds");
        }
        // Nearby river bends often need the same clearance threshold.
        // Reuse a single transform across consecutive seeds at that level.
        if (!widths || threshold != height - clearance) {
            threshold = height - clearance;
            widths.emplace(field, threshold);
        }
        for (double step : {1., .4, .1}) {
            Candidate next = refine(field, *widths, c, height, seconds, 100. * step, 1.5 * step);
            if (!next.width) {
                break;
            }
            c = next;
            printf("x %.0f y %.0f z %.0f bearing %.3f bank %.3f, estimated min/mean half-width "
                   "%.0f/%.0f m\n",
                   c.x, c.y, height, c.heading, c.bank, c.width * gridStep, c.mean * gridStep);
        }
        puts("");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
