#ifndef FLY_AIRFIELD_LIGHT
#define FLY_AIRFIELD_LIGHT
#include "scattering.glsl"

// Clear sun over the Hill Country. Relative linear radiances and angular
// concentrations are fitted across multiple views, independent of the lens.
vec3 skyLight(vec3 dir) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    // Mix two non-negative angular profiles. The horizon sees a
    // longer column of low aerosol than a ray higher in the sky.
    float broad = 1. / (1. + 11.68 * (1. - mu));
    float layer = exp2(-10.28 * max(0.,dir.z));
    vec3 sky = mix(vec3(.051,.276,.615),vec3(.356,.682,.749),layer);
    sky += mix(vec3(0.,.093,.426),vec3(0.,1.386,4.470),layer)*broad*broad;
    sky += vec3(0.,5.62,1.47)*layer*forwardLobe(mu,33.63);
    return sky;
}

AirColumn fieldAir(vec3 dir, float distanceMetres) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    float forward = forwardLobe(mu, 12.);
    float height = observer.z + dir.z * distanceMetres;
    vec3 dome = vec3(.062,.107,.276) + vec3(.454,1.228,1.448)*forward;
    vec3 dust = vec3(.077,.163,.210) + vec3(1.47,1.917,1.880)*forward;
    // The shallow aerosol both scatters and extinguishes light. Integrate
    // both density profiles along this segment, then share the optical
    // depth between their source functions. Exact for a uniform mixture.
    vec2 column = vec2(columnDensity(observer.z,height,1./4500.),
                       columnDensity(observer.z,height,1./340.));
    vec2 loss = vec2(.00042,.00027)*column;
    float total = loss.x+loss.y;
    float tr = exp2(-distanceMetres*total);
    vec3 source = mix(dome,dust,loss.y/max(total,1.e-12));
    // Low air also sees diffuse light returned by the surrounding soil.
    // Approximate half the sphere by a mixed grass and limestone surface,
    // with its contribution diminishing above the shallow layer.
    source += vec3(.086,.126,.112)*column.y;
    return AirColumn(source*(1.-tr),tr);
}

vec3 aerialPerspective(vec3 radiance, vec3 dir, float distanceMetres) {
    return transmit(fieldAir(dir,distanceMetres),radiance);
}

vec4 interpolatedAir(vec3 relative) {
    float distanceMetres=length(relative);
    AirColumn path=fieldAir(relative/max(.0001,distanceMetres),distanceMetres);
    return vec4(path.inscatter,path.through);
}
#endif
