#pragma once
#include "../../tools/survey-input.hpp"

// Offline seasonal correction. Contains modified Copernicus Sentinel data (2018).
// Input reflectances are in units of 1/10000. No extra storage at runtime.
namespace source {
inline float earlySnow(const Spectra &june, const Spectra &july, int i, float dx, float dy,
                       float nz, float julyCorrection, float summer) {
    int green = june.green[i], swir = june.swir[i];
    if (!green || !swir) {
        return summer;
    }
    // A lake may be bright in green and absorb strongly in the infrared.
    // Use the exposed July surface to distinguish it from snow on land.
    float nir = july.nir[i] * julyCorrection;
    float land = smooth(350.f, 1200.f, nir);
    float ndsi = index2(green, swir);
    if (!land || ndsi <= .04f) {
        return summer;
    }
    // Normalise the green band for local incident angle on each date.
    // June 8 overpass near 170 degrees azimuth and 51 degrees elevation.
    float cosI = std::max(0.f, (.776f - .110f * dx + .621f * dy) * nz);
    float bright = green * (.776f * nz + .4f) / (cosI + .4f);
    float confidence = land * smooth(900.f, 1800.f, bright) * smooth(.04f, .31f, ndsi);

    // Gascoin et al (2020) estimate from green and SWIR plus a second
    // estimate from seasonal brightening at the native 10 m green scale.
    float fsc = .5f + .5f * std::tanh(2.65f * ndsi - 1.42f);
    float reference = july.green[i] * julyCorrection;
    float contrast = 8200.f - reference;
    float change = clamp((bright - reference) / std::max(2000.f, contrast));
    float fraction = summer + (1.f - summer) * change;
    // Keep the index estimate where little background is exposed in July.
    float weight = .35f * smooth(1000.f, 4000.f, contrast);
    return std::max(summer, confidence * std::lerp(fsc, fraction, weight));
}
} // namespace source
