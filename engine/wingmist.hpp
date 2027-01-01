#pragma once
#include "pass.hpp"
#include "space.hpp"
#include <array>

namespace fly {
struct AirView;
struct Clouds;
struct Scene;
struct Weather;

namespace vapor {
// Three orthogonal semiaxes, in metres. The centre is relative to the
// current eye only at upload. Its fourth component is extinction in m^-1.
// The fourth components of x, y and z encode the pressure-induced
// streamline stretch. Detached wake volumes have zero stretch.
struct Volume {
    F4 centre, x, y, z;
};

// A shed parcel has a world position, birth time and drift of its own.
// Keeping the packet in doubles makes moving or changing cameras harmless.
struct Parcel {
    Point origin;
    V3 drift, tangent;
    double birth{}, radius{}, extinction{};

    Point at(double now) const { return origin + drift * (now - birth); }
};

struct Wake {
    static constexpr int limit = 24;
    std::array<Parcel, limit> parcels;
    Parcel previous;
    int count{};
};

struct Field {
    static constexpr int capacity = 2 * (Wake::limit + 7);
    std::array<Wake, 2> wakes;
    double last{-1.};
    Point centre;

    // Returns the number of nonempty ellipsoids. Output is untouched
    // during ordinary flying in unsaturated air.
    int update(const AirView &craft, const Weather &weather, double time, Point eye, Volume *out);
};
} // namespace vapor

struct WingMist {
    Pass pass;
    Buffer volumes;
    VkDeviceSize stride{};
    vapor::Field air;

    void create(const Gpu &gpu, Binding scene, const Image &depth, const Image &shadow,
                const Clouds &clouds, const Image &aircraftMap, const Image &surround);
    bool draw(VkCommandBuffer cmd, uint32_t frame, const Scene &scene, Image &hdr, Image &depth);
};
} // namespace fly
