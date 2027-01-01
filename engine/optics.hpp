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
    // Broad focus across the cockpit and landscape. Halfway in
    // reciprocal range between a fitting at 50 cm and infinity.
    static constexpr double wearableFocus = 1.;
    // Effective readout time per focal length after rectification, positive X right.
    static constexpr double scanSeconds = -.01281;
    bool automatic{};
    double compensation{};
    double shutter{};
    float compression{}; // manual dynamic range compression, normally zero
    bool glasses{};
    bool lockedEye{}; // a trace has supplied the observer's measured gain
};

struct Exposure {
    double gain{}, shutter{}, iso{}, transmission{};
    float compression{};
};

// An incident reading and a reflected-light target from a calibrated rig.
// With no measured key the default controller derives exposure from the sky.
struct MeterProfile {
    double key{};    // exposed linear luminance at the trimmed mean
    double weight{}; // weight of the reflected estimate in log exposure
    bool fixedFocus{};
    bool vision{}; // unaided view, independent of the photographic meter
};

struct LightMeter {
    // Two disjoint histograms, scenery first and opaque airframe second.
    using Histogram = std::array<uint32_t, 128>;
    double reference{}; // reciprocal of expected grey luminance
    Exposure advance(const SkyFrame &source, Sensor sensor, const Histogram *samples, double dt,
                     bool pilot = false, MeterProfile profile = {});

  private:
    double ev{}, compression{}, fast{}, slow{};
};

// Center-weighted diopter (1/m) autofocus with anti-hunting hysteresis,
// refresh-rate-independent exponential lens-motor damping, and thin-lens CoC scaling.
struct Autofocus {
    static double pupilMM(double luminance);
    static double eyeScale(double gain, uint32_t height, double tanHalfFovY = 0.);
    static double cocScale(double tanHalfFovY, uint32_t height);
    static float maxCoc(uint32_t height);

    double focusDiopter{};
    double targetDiopter{};
    bool snapping{true};

    void reset() {
        focusDiopter = targetDiopter = 0.;
        snapping = true;
    }

    double advance(double measuredDiopter, bool valid, double dt, double scalePx,
                   bool snapNow = false);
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

    float sensorHeight() const { return float(2. * std::tan(.5 * previous.verticalFov)); }

    V3 solarDirection() const { return previous.axes.local(sun); }

    void reset() { count = phase = 0; }

  private:
    Camera previous{};
    AirView aircraft{};
    V3 sun{};
    double seconds{};
    unsigned count{}, phase{};
};

struct MeterRequest {
    float reference;
    uint32_t autofocus;
    float eyePitch{}; // ray slope per pixel, zero for photographic focus
};

static_assert(sizeof(MeterRequest) == 12);

struct Optics {
    Sampling sampling;
    Image history[2];
    Pass pass[2], resolved[2], sensorHistory[2];
    unsigned write{};
    void create(const Gpu &gpu, const Image &hdr, const Image &final);

    const Pass &target() const { return pass[write]; }

    const Pass &meterPass() const { return histogram; }

    void reset() {
        sampling.reset();
        af.reset();
        cocScalePx = maxCocPx = 0.f;
        metering = priming = false;
        write = 0;
    }

    // Initialize from the next completed automatic histogram after a cut
    // or during stationary capture warm-up.
    void prime() { priming = true; }

    float focusDiopter() const { return float(af.focusDiopter); }

    float cocScale() const { return cocScalePx; }

    float maxCoc() const { return maxCocPx; }

    Exposure exposure;
    void expose(uint32_t frame, SkyFrame &source, Sensor sensor, double time, bool pilot = false,
                MeterProfile profile = {});
    bool measure(VkCommandBuffer cmd, uint32_t frame);
    void draw(VkCommandBuffer cmd, uint32_t frame, bool historyOnly = false);

  private:
    Buffer readings, dofTiles, dofParams, dofHalf;
    Pass histogram, dofDilate, dofGather;
    LightMeter meter;
    Autofocus af;
    VkDeviceSize dofTileStride{}, dofParamStride{};
    float cocScalePx{}, maxCocPx{};
    struct Frustum {
        float right, up;
    } measuredField[framesInFlight]{};
    double seconds{};
    bool autofocus{}, metering{}, observing{}, live{}, priming{}, ready[framesInFlight]{};
};
} // namespace fly
