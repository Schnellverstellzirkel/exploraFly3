#ifndef FLY_CLOUD_GROUND
#define FLY_CLOUD_GROUND
// Irradiance arriving through broken clouds. The diffuse terms are
// centred overhead. The direct footprint travels along the solar beam.
vec3 cloudFluxAt(vec2 relativeXY,float gap) {
    float depth=max(0.,gap);
    float level=1.+min(depth/512.,1.)+log2(max(1.,depth/512.));
    vec2 uv=(relativeXY+weather.xy)/cloudPeriod;
    vec2 shift=depth*cloudSlope(sun.xyz)/cloudPeriod;
    return vec3(textureLod(cloudShade,uv,level).rg,
                textureLod(cloudShade,uv+shift,level).a);
}

// Irradiance divided by pi. Channels are incident solar beam and sky,
// both expressed in horizontal irradiance units. Solve for multiple
// returns between a Lambertian ground and lossless cloud underside.
vec2 cloudGround(vec3 flux) {
    const float albedo=.18; // same lower boundary as air::Scatter
    return (albedo/(1.-albedo*(1.-flux.y)))*vec2(flux.x+flux.z,flux.y);
}
#endif
