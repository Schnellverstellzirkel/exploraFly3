#ifndef FLY_AIRFIELD_LIGHT
#define FLY_AIRFIELD_LIGHT
#include "scattering.glsl"

// Clear low sun over the Hill Country. Relative linear radiances and angular
// concentrations are fitted across multiple views, independent of the lens.
vec3 skyLight(vec3 dir) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    float broad = 1. / (1. + 4.5 * (1. - mu));
    vec3 sky = mix(vec3(.073,.304,.588),vec3(.376,.964,1.018),
                   exp2(-17.5 * max(0., dir.z)));
    sky += vec3(.055,.294,.578) * broad*broad;
    sky += vec3(.295,.504,.213) * forwardLobe(mu, 37.85);
    return sky;
}

vec3 aerialPerspective(vec3 radiance, vec3 dir, float distanceMetres) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    float forward = forwardLobe(mu, 4.5);
    float height = observer.z + dir.z * distanceMetres;
    vec3 dome = vec3(.063,.110,.279) + vec3(.252,.682,.804)*forward;
    vec3 dust = vec3(.124,.137,.151)*forward;
    AirColumn path = lowAir(observer.z, height, distanceMetres, vec2(.00042,.00181),
                            vec2(1./4500.,1./340.), dome, dust);
    return transmit(path, radiance);
}
#endif
