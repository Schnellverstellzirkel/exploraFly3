#include "cloudconstants.glsl"
layout(binding=CLOUD_LIGHT_BINDING) uniform sampler2D cloudShade;

#include "cloudground.glsl"

// XY in eye-relative metres, altitude above sea level. The moving atlas
// is projected onto the cloud base along the solar beam.
float cloudLight(vec2 relativeXY,float height) {
    float z=height-weather.z;
    if(weather.w<=0.||z>=cloudDepth)return 1.;
    vec2 uv=(relativeXY+weather.xy-z*cloudSlope(sun.xyz))/cloudPeriod;
    vec3 profile=textureLod(cloudShade,uv,0.).rgb;
    if(z<=0.)return profile.x;
    vec2 bounds=profile.yz/max(1.-profile.x,.001);
    float rising=smoothstep(bounds.x,bounds.y+.002,z/cloudDepth);
    return mix(profile.x,1.,rising);
}

// Levels 1 to 5 of the same atlas hold the slab flux seen from below.
// As the receiver climbs, shrink its footprint on the cloud base.
vec3 cloudAmbient(vec2 relativeXY,float height) {
    float gap=weather.z-height;
    if(weather.w<=0.||gap<=-cloudDepth)return ambient.rgb;
    vec3 flux=cloudFluxAt(relativeXY,gap);
    vec2 transfer=flux.xy+(1.-flux.y)*cloudGround(flux);
    vec3 response=ambient.rgb*transfer.y+direct.rgb*(max(sun.z,0.)*.318309886*transfer.x);
    return mix(response,ambient.rgb,smoothstep(0.,cloudDepth,-gap));
}
