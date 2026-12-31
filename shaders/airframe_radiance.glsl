// The scene probe stores radiance, not irradiance. Estimate the conditional
// mean of the lower hemisphere at a pair of broad, downward directions.
// Projected area and local visibility are already in aircraftSky() and AO.
// Use the smooth normal so a rivet cannot steer the diffuse footprint.
vec3 lowerHemisphere(vec3 n){
    vec3 axis=normalize(vec3(n.xy,min(-.2,n.z-.72)));
    vec2 uv=probeUv(axis,-1.);
    vec2 side=vec2(-axis.y,axis.x)*vec2(.058,.116);
    // When the axis is vertical the two taps coincide. Both footprints
    // are still entirely inside the padded lower paraboloid at level 3.
    vec3 a=textureLod(surroundings,uv+side,3.).rgb;
    vec3 b=textureLod(surroundings,uv-side,3.).rgb;
    return .5*(a+b);
}

// Single-scatter directional reflectance of GGX/Smith with Schlick Fresnel.
// Fit E (unit mirror) and B (the fifth-power term) separately against the
// hemisphere integral. See research/wyvernlight. This avoids applying the
// Fresnel value of a single mirror direction to the entire rough lobe.
vec3 airframeDFG(vec3 f0,float nv,float rough){
    float r=clamp(rough,.12,1.);
    float a=r*r,a2=a*a;
    float loss=nv*a2*(1.732-2.274*nv+a*(1.660+4.748*nv));
    float E=1.-max(0.,loss)/(a2*(1.+6.222*nv)+.349*nv*nv);
    float t=1.-nv;
    float B=(pow5(t)*(1.4423+1.9355*r)+a*((.5848-.7393*t)*t-.04128))
           /(1.+r*(9.296+nv*(44.105*nv-15.779)+r*(84.611*r-76.329*nv-15.075)));
    return f0*E+(1.-f0)*clamp(B,0.,E);
}
