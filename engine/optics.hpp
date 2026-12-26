#pragma once
#include "aircraft.hpp"
#include "sky.hpp"
#include <array>

namespace fly {
// Rectified action camera. The mount sets the horizontal field of view.
inline double actionFov(double aspect, double horizontal = rad(92)) {
    return 2 * std::atan(std::tan(horizontal * .5) / aspect);
}

// A fixed-aperture action camera. Manual mode preserves Light::exposure.
// Compensation is in stops. Positive shutter fixes the time in seconds,
// using neutral density as needed to maintain the selected exposure.
struct Sensor {
    bool automatic{};
    double compensation{};
    double shutter{};
    float compression{}; // manual dynamic range compression, normally zero
    bool glasses{};
};

struct Exposure {
    double gain{}, shutter{}, iso{}, transmission{};
    float compression{};
};

struct LightMeter {
    // Two disjoint histograms, scenery first and opaque airframe second.
    using Histogram = std::array<uint32_t, 128>;
    double reference{}; // reciprocal of expected grey luminance
    Exposure advance(const SkyFrame &source, Sensor sensor, const Histogram *samples, double dt,
                     bool pilot = false);

  private:
    double ev{}, compression{};
};

// Three dot products on (pixel centre X,Y,1,1/axial distance) give a
// homogeneous pixel position in the previous, centred camera.
struct Reprojection {
    F4 x, y, z;
};

struct ResolveFrame {
    Reprojection world, body;
    F4 filter; // XY sample offset in pixels, Z current weight, W exposure
    F4 sensor; // X dynamic range compression
};

struct Sampling {
    ResolveFrame data{};
    Camera advance(VkExtent2D size, Camera camera, const AirView &craft, Light light, double time);

    bool cut() const { return count == 1; }

    void reset() { count = phase = 0; }

  private:
    Camera previous{};
    AirView aircraft{};
    V3 sun{};
    double seconds{};
    unsigned count{}, phase{};
};

struct Optics {
    Sampling sampling;
    Image history[2];
    Pass pass[2], resolved[2];
    unsigned write{};
    void create(const Gpu &gpu, const Image &hdr, const Image &final);

    const Pass &target() const { return pass[write]; }

    const Pass &meterPass() const { return histogram; }

    void reset() {
        sampling.reset();
        metering = priming = false;
        write = 0;
    }

    // Offline warm-up only. Initialize from the next completed automatic
    // histogram while keeping the world clock and temporal history fixed.
    void prime() { priming = true; }

    Exposure exposure;
    void expose(uint32_t frame, SkyFrame &source, Sensor sensor, double time, bool pilot = false);
    bool measure(VkCommandBuffer cmd, uint32_t frame);
    void draw(VkCommandBuffer cmd, uint32_t frame, bool historyOnly = false);

  private:
    Buffer readings;
    Pass histogram;
    LightMeter meter;
    double seconds{};
    bool metering{}, priming{}, ready[framesInFlight]{};
};
} // namespace fly
