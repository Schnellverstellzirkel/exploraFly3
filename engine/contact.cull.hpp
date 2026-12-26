#pragma once
#include "contact.wedge.hpp"
#include <limits>

namespace fly::contact {
// Restrict both faces to the piece's projected rectangle. New vertices
// can only occur at rectangle corners or on the shared SW–NE diagonal.
inline double ceiling(Cell cell, Bounds piece, double x, double y) {
    double x0 = std::max(0., piece.low.x - x);
    double y0 = std::max(0., piece.low.y - y);
    double x1 = std::min(spacing, piece.high.x - x);
    double y1 = std::min(spacing, piece.high.y - y);
    double peak = std::max(
        {cell.height(x0, y0), cell.height(x0, y1), cell.height(x1, y0), cell.height(x1, y1)});
    double a = std::max(x0, y0), b = std::min(x1, y1);
    if (a <= b) {
        double d = cell.ne > cell.sw ? b : a;
        peak = std::max(peak, cell.height(d, d));
    }
    return peak + cushion;
}

struct Extrema {
    static constexpr double infinity = std::numeric_limits<double>::infinity();
    double left = infinity, right = -infinity, bottom = infinity, top = -infinity, low = infinity;

    void include(V3 p) {
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        bottom = std::min(bottom, p.y);
        top = std::max(top, p.y);
        low = std::min(low, p.z);
    }
};

// Interpolated endpoint minima are lower bounds on the instantaneous
// minima of all chords. Maxima work symmetrically. Expanding by the
// curvature bound encloses every intermediate pose including hinges.
struct Window {
    Extrema a, b;

    bool clip(Interval &times, double x, double y, double high, double pad) const {
        return times.clip(a.low - high - pad, b.low - a.low) &&
               times.clip(a.left - x - spacing - pad, b.left - a.left) &&
               times.clip(x - a.right - pad, a.right - b.right) &&
               times.clip(a.bottom - y - spacing - pad, b.bottom - a.bottom) &&
               times.clip(y - a.top - pad, a.top - b.top);
    }
};
} // namespace fly::contact
