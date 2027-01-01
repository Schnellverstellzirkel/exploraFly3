#pragma once
#include "traveler_seat.hpp"
#include "timeline.hpp"

namespace fly::traveler {
// Borrow for one call. A resize can rebuild the survey while the pilot
// keeps flying. Origin and width refer to the outside edge of its mesh.
struct Airfield {
    Gear::Surface ground;
    double elevation, west, south, width;
    template <class Site>
    explicit Airfield(const Site &site)
        : ground(site), elevation(site.elevation), west(site.ground.lattice.x),
          south(site.ground.lattice.y),
          width(double(site.ground.lattice.z) * site.ground.far.width) {}

    double margin(Point p) const;
};

struct AircraftState {
    Flight flight;
    Gear gear;
    Seat seat;
    void advance(const Pilot &pilot, Airfield site, double dt);
};

// A takeover is a change in who controls the plane. The view and audio
// continue on their old clock. Only a respawn starts a new sound segment.
struct Run {
    AircraftState state;
    Timeline clock;
    Pilot command;
    Point home;
    double start{};
    int recovery{};

    void take(const ApproachTrack &track, double at, Airfield site);
    void flaps();
    bool step(const Pilot &pilot, Airfield site);
    AircraftState preview(Airfield site) const;
    double time() const { return start + clock.shown(); }

  private:
    void returnToAir(Airfield site);
};
} // namespace fly::traveler
