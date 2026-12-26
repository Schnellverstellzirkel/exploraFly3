#include "flight.hpp"
#include "flightdeck.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include "telemetry.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using namespace fly;

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::invalid_argument("Provide output PNG path and optional toggle mask");
    }
    int mode = argc > 2 ? std::atoi(argv[2]) : 6;
    VkExtent2D size{1920, 1080};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Flightdeck deck;
    deck.create(gpu, renderer.final);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Telemetry perf;
    Frames frames;
    frames.create(gpu);
    Airframe aircraft;
    aircraft.speed = 126.;
    aircraft.pose = attitude(rad(113), rad(-3), rad(13));
    aircraft.power = .79;
    aircraft.actuators = {.pitch = .12, .roll = .23, .yaw = .04};
    Scene state;
    state.camera.axes = orientation(rad(113), rad(-3));
    state.camera.verticalFov = rad(52);
    state.light.sun = orientation(rad(175), rad(19)).forward;
    state.aircraft.visible = true;
    state.aircraft.rpm = 1200;
    state.aircraft.axes = aircraft.pose.axes();
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    for (int i = 0; i < 128; ++i) {
        auto &frame = frames.slots[i % framesInFlight];
        frame.wait();
        auto now = Clock::now();
        if (i >= 2) {
            perf.push(std::chrono::duration<double, std::milli>(now - previous).count(),
                      &frame.report);
        }
        previous = now;
        auto cmd = frame.begin();
        state.time = double(i) / 180.;
        state.camera.eye =
            Point{-4400., 9230., 59.} + state.camera.axes.forward * (state.time * aircraft.speed);
        aircraft.location = state.camera.eye + state.camera.axes.forward * 21. - zenith * 1.1;
        state.aircraft.centre = aircraft.location;
        state.aircraft.frontAngle = state.time * state.aircraft.rpm * pi / 30.;
        state.aircraft.rearAngle = rad(42) - state.aircraft.frontAngle;
        renderer.record(cmd, frame.index, field, state, &frame);
        auto agl = aircraft.location.z - field.ground(aircraft.location);
        deck.draw(frame, renderer.final,
                  {bool(mode & 1), bool(mode & 2), bool(mode & 4), &aircraft, agl, &perf});
        frame.mark("overlay");
        if (i == 127) {
            renderer.final.readback(cmd, copy);
        }
        frame.submit();
    }
    frames.drain();
    savePng(argv[1], size, copy);
    printf("Illustrative offscreen camera flight. Terrain adapted from © Kartverket, CC BY 4.0.\n");
} catch (const std::exception &error) {

    fprintf(stderr, "%s\n", error.what());
    return 2;
}
