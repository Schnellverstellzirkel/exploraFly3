#ifndef FLY_SOLAR_HALO_GLSL
#define FLY_SOLAR_HALO_GLSL

// Fraction of direct irradiance in the near-sun aureole. The observer
// and the atmospheric source use the same normalized angular profile.
const float haloFraction=.009;
const float airfieldHaloFraction=.003;
const float sunRadius=.00465;

float angularHalo(float chord2) {
    const float core2=.006*.006;
    return 1./(3.14159265359*log(1.+4./core2)*(chord2+core2));
}
#endif
