#include "flightdecklayout.hpp"
#include "flight.hpp"
#include "telemetry.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>

using namespace fly;
using namespace fly::deck;

static uint64_t allocations;
extern "C" void *__real__Znwm(size_t);
extern "C" void *__real__Znam(size_t);

extern "C" void *__wrap__Znwm(size_t n) {
    ++allocations;
    return __real__Znwm(n);
}

extern "C" void *__wrap__Znam(size_t n) {
    ++allocations;
    return __real__Znam(n);
}

namespace {
using Clock = std::chrono::steady_clock;

void checkInstruments() {
    Airframe a;
    a.speed = 1852. / 3600. * 243;
    a.location.z = .3048 * 3456;
    a.power = .417;
    a.actuators = {.pitch = .3, .roll = -.8, .yaw = .17};
    FlightdeckData input{.aircraft = &a, .agl = .3048 * 100};
    for (double yaw : {-359.9, -181., -1., -.1, 0., .1, 1., 179.8, 180., 257., 359.8, 360., 720.}) {
        for (double pitch : {-90., -89., -45., 0., 45., 89., 90.}) {
            for (double roll : {-179.9, -90., -31., 0., 31., 90., 179.9}) {
                a.pose = attitude(rad(yaw), rad(pitch), rad(roll));
                auto i = read(input);
                assert(std::abs(i.knots - 243.) < 1e-8);
                assert(std::abs(i.feet - 3456.) < 1e-8);
                assert(std::abs(i.clearance - 100.) < 1e-8);
                assert(std::abs(i.throttle - 41.7) < 1e-8);
                assert(i.roll == -.8f && i.pitch == .3f && i.yaw == .17f);
                if (std::abs(pitch) == 90.) {
                    assert(std::isnan(i.heading) && std::isnan(i.bank));
                } else {
                    assert(i.heading == (int(std::round(yaw)) + 720) % 360);
                    assert(std::abs(i.bank - roll) < 1e-8);
                }
            }
        }
    }
    assert(read(input).status == "Cruise");
    // THR follows the cockpit lever through the engine's spool delay.
    a.lever = .82;
    assert(std::abs(read(input).throttle - 82.) < 1e-8);
    a.actuators.cruise = false;
    assert(read(input).status == "Glide");
    a.actuators.boost = .5;
    assert(read(input).status == "Power");
    a.actuators.brake = .8;
    assert(read(input).status == "Brake");
    input.status = "Paused";
    assert(read(input).status == "Paused");
    assert(std::isnan(read({}).feet));
}

size_t checkSheet(const Packet &out, uint32_t count, VkExtent2D size, int atlasHeight) {
    std::vector<uint8_t> touched(size_t(size.width) * size.height);
    size_t area = 0;
    bool compact = false;
    for (uint32_t i = 0; i < count; ++i) {
        auto [xy, wh, uv, paint] = out.pieces[i];
        uint32_t x = xy & 65535, y = xy >> 16, w = wh & 65535, h = wh >> 16;
        uint32_t u = uv & 65535, v = uv >> 16, shape = paint >> 24;
        assert(x + w <= size.width && y + h <= size.height);
        assert(w > 0 && h > 0 && shape <= deck::hint);
        compact |= shape == deck::hint;
        if (shape == text || shape == deck::hint) {
            assert(u + w <= Type::pitch && v + h <= uint32_t(atlasHeight));
        }
        if (shape == graph) {
            assert(u + w <= out.graphWidth && v + h <= out.graphHeight);
        }
        if (shape == deck::stick) {
            assert(u + w <= out.stickWidth && v + h <= out.stickHeight);
        }
        area += w * h;
        for (uint32_t j = y; j < y + h; ++j) {
            auto line = touched.data() + j * size.width + x;
            for (uint32_t k = 0; k < w; k++) {
                assert(line[k] == 0);
                line[k] = 1;
            }
        }
    }
    for (uint32_t j = 0; j < size.height; ++j) {
        auto first = touched.data() + j * size.width;
        auto last = first + size.width;
        auto start = std::find(first, last, 1);
        auto end = std::find(start, last, 0);
        // Hints can sit alongside instruments on the same scanline.
        assert(compact || std::find(end, last, 1) == last);
    }
    return area;
}

void checkAtlas(const Type &type, std::span<const uint8_t> sheet) {
    for (auto &face : type.faces) {
        assert(face.width("0") == face.width("1") && face.width("0") == face.width("9"));
        for (size_t c = 0; c < face.glyphs.size(); ++c) {
            auto g = face.glyphs[c];
            assert(g.width && g.x + g.width <= Type::pitch);
            assert(size_t(g.y + face.height) * Type::pitch <= sheet.size());
            unsigned sum = 0;
            for (int y = g.y; y < g.y + face.height; ++y) {
                for (int x = g.x; x < g.x + g.width; ++x) {
                    sum += sheet[size_t(y) * Type::pitch + x];
                }
            }
            assert((c == 0) == !sum);
        }
    }
    auto &face = type.atMost(18);
    assert(face.cap == 18);
    std::string_view chars = "°©·?";
    assert(face.next(chars).x == face.glyphs[95].x);
    assert(face.next(chars).x == face.glyphs[96].x);
    assert(face.next(chars).x == face.glyphs[97].x);
    assert(chars == "?");
}

void checkHistory(const Type &type) {
    Telemetry perf(4.);
    Packet out{};
    FlightdeckData in{.performance = true, .timing = &perf};
    auto sample = [&](int i) { return (out.samples[i / 4] >> (8 * (i % 4))) & 255; };
    auto update = [&]() { assert(layout(out, type, {1920, 1080}, in) > 0); };
    update();
    assert(!sample(119));
    perf.push(4.);
    update();
    assert(!sample(118) && sample(119) == 128);
    perf.push(12.);
    perf.push(12.);
    update();
    assert(sample(117) == 128 && sample(118) == 85 && sample(119) == 64);
    for (int i = 0; i < 120; ++i) {
        perf.push(2.);
    }
    update();
    assert(sample(0) == 170 && sample(119) == 170);
    perf.push(10000.);
    update();
    assert(sample(118) == 170 && sample(119) == 1);
    perf.reset();
    update();
    assert(!sample(0) && !sample(119));
}
} // namespace

int main(int argc, char **) {
    checkInstruments();
    Type type;
    auto start = Clock::now();
    auto atlas = type.rasterize();
    auto build = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    checkAtlas(type, atlas);
    checkHistory(type);
    printf("R8 coverage atlas %zu B (%zu faces) %.3f ms startup\n", atlas.size(), type.faces.size(),
           build);
    Airframe a;
    a.location.z = 1720;
    a.pose = attitude(rad(71), rad(-12), rad(41));
    a.speed = 120;
    a.power = .8;
    Telemetry perf;
    for (int i = 0; i < 120; i++) {
        perf.push(1000. / (180 + i));
    }
    Packet out{};
    Packet cached{};
    GuideCache cache;
    constexpr VkExtent2D dimensions[]{{0, 0},       {31, 31},     {64, 32},     {200, 100},
                                      {320, 240},   {360, 640},   {416, 360},   {640, 360},
                                      {713, 401},   {1024, 576},  {720, 1280},  {1280, 720},
                                      {1600, 900},  {1919, 1079}, {1920, 1080}, {2560, 1440},
                                      {3840, 2160}, {2160, 3840}, {4095, 2161}};
    uint32_t peakCount = 0;
    for (auto size : dimensions) {
        for (int flags = 0; flags < 16; ++flags) {
            FlightdeckData in{bool(flags & 1), bool(flags & 2), bool(flags & 4), &a, 345., &perf};
            in.hints = flags & 8;
            in.azerty = flags & 4;
            auto before = allocations;
            auto n = layout(out, type, size, in);
            assert(before == allocations);
            for (int retry = 0; retry < 3; ++retry) {
                assert(layout(cached, type, size, in, &cache) == n);
                assert(!std::memcmp(cached.pieces, out.pieces, n * sizeof(Piece)));
            }
            if (!flags) {
                assert(!n);
            }
            if (flags && size.width >= 640 && size.height >= 360) {
                assert(n);
            }
            peakCount = std::max(n, peakCount);
            auto area = checkSheet(out, n, size, int(atlas.size() / Type::pitch));
            if (size.width == 1920 || (flags == 7 && size.width >= 640)) {
                printf("%ux%u %d flags %u pieces, %zu pixels (%.2f%%), %zu B active\n", size.width,
                       size.height, flags, n, area, 100. * area / (size.width * size.height),
                       n ? offsetof(Packet, pieces) + n * sizeof(Piece) : 0);
            }
        }
    }
    FlightdeckData live{true, true, true, &a, 345., &perf};
    // Same slot, changed credit and active values. Verify that cached
    // commands never leak across modes, sizes, or replacement content.
    for (auto credit : {"First", "Other", "Other", "A third credit"}) {
        live.credit = credit;
        a.speed += .55;
        auto n = layout(out, type, {1920, 1080}, live);
        assert(layout(cached, type, {1920, 1080}, live, &cache) == n);
        assert(!std::memcmp(cached.pieces, out.pieces, n * sizeof(Piece)));
    }
    live.status = "Wide WMWMWMWM";
    live.credit =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ  abcdefghijklmnopqrstuvwxyz  ©  0123456789  ~!@#$%^&*()";
    for (uint32_t h = 32; h < 4321; h += 13) {
        for (uint32_t w : {h / 2, h, h * 4 / 3, h * 16 / 9, h * 21 / 9}) {
            auto n = layout(out, type, {w, h}, live);
            assert(layout(cached, type, {w, h}, live, &cache) == n);
            assert(layout(cached, type, {w, h}, live, &cache) == n);
            assert(!std::memcmp(cached.pieces, out.pieces, n * sizeof(Piece)));
            peakCount = std::max(peakCount, n);
            if (w >= 640 && h >= 360) {
                assert(n);
            }
        }
    }
    printf("Peak %u pieces, %zu B reserved per frame slot, no layout allocations\n", peakCount,
           sizeof(Packet));
    if (argc > 1) {
        for (int flags : {0, 1, 2, 4, 6, 7}) {
            FlightdeckData in{bool(flags & 1), bool(flags & 2), bool(flags & 4), &a, 345., &perf};
            std::array<double, 1024> ns;
            for (auto &sample : ns) {
                auto t = Clock::now();
                for (int i = 0; i < 16; ++i) {
                    a.speed += .001;
                    auto n = layout(cached, type, {1920, 1080}, in, &cache);
                    asm volatile("" : : "r"(n) : "memory");
                }
                sample = std::chrono::duration<double, std::nano>(Clock::now() - t).count() / 16.;
            }
            std::sort(ns.begin(), ns.end());
            printf("%d flags CPU median %.1f p95 %.1f p99 %.1f ns\n", flags, ns[511], ns[972],
                   ns[1013]);
        }
    }
}
