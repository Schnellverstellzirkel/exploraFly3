#include "loft.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <stdexcept>
using namespace fly;
using namespace fly::wyvern;

namespace {
double ns() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        throw std::runtime_error("Thread CPU clock");
    }
    return double(t.tv_sec) * 1e9 + t.tv_nsec;
}

void report(const char *label, std::vector<double> &t) {
    std::sort(t.begin(), t.end());
    std::printf("%s CPU µs p50/95/99 %.1f/%.1f/%.1f\n", label, t[t.size() / 2] * .001,
                t[(t.size() - 1) * 95 / 100] * .001, t[(t.size() - 1) * 99 / 100] * .001);
}
} // namespace

int main(int argc, char **argv) {
    int runs = argc > 1 ? std::atoi(argv[1]) : 100;
    if (runs < 10 || runs > 5000) {
        return 1;
    }
    Builder b;
    b.vertices.reserve(32768);
    b.indices.reserve(131072);
    std::vector<double> common, head;
    for (int i = -8; i < runs; i++) {
        b.vertices.clear();
        b.indices.clear();
        double begin = ns();
        b.crew();
        double middle = ns();
        b.aviator();
        double end = ns();
        if (i >= 0) {
            common.push_back(middle - begin);
            head.push_back(end - middle);
        }
    }
    std::printf("%d builds · %zu verts · %zu indices · %zu bytes\n", runs, b.vertices.size(),
                b.indices.size(),
                b.vertices.size() * sizeof(Vertex) + b.indices.size() * sizeof(uint32_t));
    report("body", common);
    report("head", head);
}
