#include "audio.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <thread>
using namespace fly;

int main() {
    SoundMailbox box;
    if (box.latest().rpm != 0) {
        return 1;
    }
    const auto &held = box.latest();
    for (int i = 1; i < 10; ++i) {
        box.publish({.rpm = float(i)});
    }
    if (held.rpm != 0 || box.latest().rpm != 9 || box.latest().rpm != 9) {
        return 2;
    }
    constexpr int n = 300000;
    auto start = std::chrono::steady_clock::now();
    std::thread writer([&] {
        for (int i = 10; i <= n; ++i) {
            float tick = float(i);
            box.publish({.rpm = tick, .speed = tick + 10, .range = tick + 1, .volume = tick + 2});
        }
    });
    float last = 9;
    int seen = 0, errors = 0;
    for (int i = 0; i < n * 100 && last < n; ++i) {
        const auto &s = box.latest();
        if (s.rpm != last) {
            errors += (s.rpm < last || s.speed != s.rpm + 10 || s.range != s.rpm + 1 ||
                       s.volume != s.rpm + 2);
            ++seen;
        }
        last = s.rpm;
    }
    writer.join();
    double ns =
        std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
    printf("Audio mailbox · %d snapshots · %d consumed · %d incoherent · %.1f ns/update incl. "
           "reader\n",
           n, seen, errors, ns / n);
    return errors || box.latest().rpm != n ? 3 : 0;
}
