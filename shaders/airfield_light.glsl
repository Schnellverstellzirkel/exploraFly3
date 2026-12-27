#ifndef FLY_AIRFIELD_LIGHT
#define FLY_AIRFIELD_LIGHT
#include "scattering.glsl"

// Clear low sun over the Hill Country. Relative linear radiances and angular
// concentrations are fitted across multiple views, independent of the lens.
vec3 skyLight(vec3 dir) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    // Mix two non-negative angular profiles. The horizon sees a
    // longer column of low aerosol than a ray higher in the sky.
    float broad = 1. / (1. + 4.893 * (1. - mu));
    float layer = exp2(-14.62 * max(0.,dir.z));
    vec3 sky = mix(vec3(.078,.326,.590),vec3(.378,.752,.774),layer);
    sky += mix(vec3(0.,0.,.511),vec3(0.,.734,1.260),layer)*broad*broad;
    sky += vec3(0.,1.090,.658)*forwardLobe(mu,29.76);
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
