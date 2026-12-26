#pragma once
#include "source.hpp"
#include "space.hpp"

namespace farm {
using fly::V3;

inline V3 grassRGB(Bands b) {
    // Orthogonal-projector ridge fit to field measurements in Bad Lauchstädt.
    // Measured MSI S2A spectral responses v5 -> D65 CIE1931 linear sRGB.
    // Each row sums to one. The sky and sun colours belong to the renderer.
    V3 dn{double(b.red), double(b.green), double(b.blue)};
    return V3{dot(dn, {.7327059, .4773124, -.2100183}), dot(dn, {-.0137383, .7703357, .2434026}),
              dot(dn, {-.1850063, -.2745825, 1.4595888})} *
           .0001;
}
} // namespace farm
