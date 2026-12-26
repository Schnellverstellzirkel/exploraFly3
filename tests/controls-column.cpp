#include "cockpit.hpp"
#include <chrono>
#include <ctime>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace fly::wyvern;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void surfaces(const Builder &b) {
    int bad = 0;
    std::array<unsigned, 6> vertices{}, triangles{};
    for (auto &v : b.vertices) {
        require(std::abs(norm2(v.normal.xyz()) - 1.) < 1.e-5, "invalid normal");
        require(v.normal.w >= 0. && v.normal.w <= 1., "invalid occlusion");
        require(v.param.z == 0 || v.param.z == 3 || v.param.z == 4 || v.param.z == 5,
                "invalid part");
        require(std::isfinite(v.param.x + v.param.y + v.param.w), "invalid parameters");
        ++vertices[int(v.param.z)];
    }
    for (size_t j = 0; j < b.indices.size(); j += 3) {
        auto &a = b.vertices.at(b.indices.at(j));
        auto &u = b.vertices.at(b.indices.at(j + 1));
        auto &v = b.vertices.at(b.indices.at(j + 2));
        for (auto p : {&u, &v}) {
            require(a.point.w == p->point.w && a.param.z == p->param.z && a.param.w == p->param.w,
                    "inconsistent triangle");
        }
        auto n = cross(u.point.xyz() - a.point.xyz(), v.point.xyz() - a.point.xyz());
        double d = dot(n, a.normal.xyz() + u.normal.xyz() + v.normal.xyz());
        if (!(d > 0 && norm2(n) > 1e-20)) {
            if (++bad <= 6) {
                std::fprintf(stderr, "bad face %zu, xyz %.5f %.5f %.5f, normal dot %.6g\n", j / 3,
                             a.point.x, a.point.y, a.point.z, d);
            }
        }
        ++triangles[int(a.param.z)];
    }
    for (int p : {0, 3, 4, 5}) {
        std::printf("part %d · %u vertices, %u triangles\n", p, vertices[p], triangles[p]);
        require(vertices[p] && triangles[p], "missing control");
    }
    require(!bad, "backwards or degenerate triangle");
}

void contact(const Builder &b) {
    std::array<int, 4> matches{};
    Axes tread = orientation(0, -.34);
    for (auto &v : b.vertices) {
        V3 p = v.point.xyz();
        if (v.param.z == 3 && v.point.w == float(rocker) && v.param.w == 15) {
            V3 d = p - V3{0, .145, 1.097};
            if (std::abs(d.z) < 1.e-6) {
                double r = fly::length(d);
                require(r >= .01899 && r <= .02001, "stick grip radius");
                ++matches[0];
            }
        }
        if (v.param.z == 4 && v.point.w == float(rocker) && v.param.w == 0) {
            V3 d = p - V3{-.292, .056, 1.002};
            if (std::abs(d.x) < .034) {
                require(std::abs(std::hypot(d.y, d.z) - .023) < 1.e-6, "throttle grip radius");
                ++matches[1];
            }
        }
        if (v.param.z == 5) {
            require(std::abs(p.x) > .029 && p.y - .053 > .39 && p.y + .053 < .72,
                    "pedal sweep bounds");
            auto d = tread.local(p - V3{std::copysign(.13, p.x), .552, .461});
            if (std::abs(d.x) < .052) {
                require(d.y > -.00001, "plate enters sole");
                if (d.y < .00001) {
                    ++matches[p.x > 0 ? 2 : 3];
                }
            }
        }
        require(p.z > .292 - 1.e-6, "control below cockpit floor");
        if (p.z < .316 && std::abs(p.x) > .065) {
            require(std::abs(p.x) < .214 && p.y > .39 && p.y < .72, "runner outside footwell");
        }
    }
    for (auto n : matches) {
        require(n >= 8, "missing hand or foot contact");
    }
}

double cpuUs() {
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec * 1.e6 + t.tv_nsec * .001;
}

void timing(Builder &b) {
    using Clock = std::chrono::steady_clock;
    auto nv = b.vertices.size(), ni = b.indices.size();
    std::array<double, 241> us{}, cpu{};
    for (size_t j = 0; j < us.size(); ++j) {
        b.vertices.clear();
        b.indices.clear();
        double t = cpuUs();
        auto start = Clock::now();
        controls(b);
        us[j] = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        cpu[j] = cpuUs() - t;
        require(nv == b.vertices.size() && ni == b.indices.size(), "unstable mesh");
    }
    std::sort(us.begin(), us.end());
    std::sort(cpu.begin(), cpu.end());
    std::printf("static mesh %zu vertices · %zu triangles · %zu B · %zu builds "
                "p50/p95/p99 %.1f/%.1f/%.1f us\n",
                nv, ni / 3, nv * sizeof(Vertex) + ni * sizeof(uint32_t), us.size(), us[120],
                us[228], us[238]);
    std::printf("thread CPU p50/p95/p99 %.1f/%.1f/%.1f us\n", cpu[120], cpu[228], cpu[238]);
}
} // namespace

int main(int argc, char **) try {
    Builder b;
    b.part = 8;
    b.detail = 2;
    b.occlusion = .5;
    controls(b);
    require(b.part == 8 && b.detail == 2 && b.occlusion == .5, "builder state leaked");
    surfaces(b);
    contact(b);
    if (argc > 1) {
        timing(b);
    }
} catch (const std::exception &err) {

    std::fprintf(stderr, "%s\n", err.what());
    return 1;
}
