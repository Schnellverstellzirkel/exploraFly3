// climate.b already integrates the projected opening of the *coarse*
// survey normal over the terrain horizon. Factor out its unobstructed
// view before reorienting the sky to the displaced, shaded surface.
// All fluxes here are irradiance / pi, in the same units as incidentSky.
vec3 slopeFlux(vec3 n,vec3 broad,float visible,vec3 skyFlux,float clarity,float cloud,
               float foliage,float snow) {
    float access=clamp(2.*visible/(1.+broad.z),0.,1.);
    float view=access*(.5+.5*n.z);
    vec3 skylight=incidentSky(n,skyFlux,clarity)*access;
    // The complement of the sky opening receives one diffuse return from
    // the surroundings. Use footprint-averaged reflectances, so a blade
    // of grass or a rock chip never turns into a local light source.
    vec3 rho=mix(vec3(.129,.123,.11),vec3(.062,.076,.034),foliage);
    rho=mix(rho,vec3(.545,.592,.633),snow);
    vec3 horizon=skyFlux*access+direct.rgb*(max(sun.z,0.)*cloud/pi);
    return skylight+rho*horizon*(1.-view);
}

// The normal distribution lives on the visible facet. Account for the
// part of it occluded by the geometric tangent at a grazing sun angle.
float tangentVisibility(vec3 base,vec3 n,vec3 light) {
    float q=max(0.,dot(n,light))*max(0.,dot(base,n));
    float g=clamp(dot(base,light)/max(q,1.e-5),0.,1.);
    return g*(1.+g*(1.-g));
}
