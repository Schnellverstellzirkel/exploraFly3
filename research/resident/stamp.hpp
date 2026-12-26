#pragma once
#include <sys/resource.h>
#include <chrono>
#include <cstdio>

namespace resident_lab {
using Clock = std::chrono::steady_clock;

struct Mark {
    rusage data{};
    Clock::time_point time{};

    Mark() {
        getrusage(RUSAGE_SELF, &data);
        time = Clock::now();
    }

    void elapsed(const char *label) {
        Mark now;
        auto ms = [](timeval t) { return t.tv_sec * 1000. + t.tv_usec * .001; };
        printf("%s,%.3f,%.3f,%.3f,%ld,%ld\n", label,
               std::chrono::duration<double, std::milli>(now.time - time).count(),
               ms(now.data.ru_utime) - ms(data.ru_utime), ms(now.data.ru_stime) - ms(data.ru_stime),
               now.data.ru_minflt - data.ru_minflt, now.data.ru_maxrss);
        *this = now;
    }
};
} // namespace resident_lab
