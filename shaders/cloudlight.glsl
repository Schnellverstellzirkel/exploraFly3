#include "cloudconstants.glsl"
layout(binding=CLOUD_LIGHT_BINDING) uniform sampler2D cloudShade;

#include "cloudground.glsl"

// 5-tap clamped Catmull-Rom bicubic reconstruction (Jimenez / Pettineo cross
// filter) on the RGSS-prefiltered 768x768 cloud shadow atlas. Eliminates
// 42.67 m bilinear diamond/sawtooth artifacts on snowfields and water while
// allowing a mathematically exact 1-tap fast-path on clear sky and dense cores.
void cloudCubicCoords(vec2 uv,out vec2 tc0,out vec2 tc12,out vec2 tc3,out vec4 k0123,out float k4) {
    vec2 texSize=vec2(textureSize(cloudShade,0));
    vec2 invSize=1./texSize;
    vec2 pos=uv*texSize-.5;
    vec2 tc=floor(pos);
    vec2 f=pos-tc;
    vec2 f2=f*f,f3=f2*f;
    vec2 w0=f2-.5*(f3+f);
    vec2 w1=1.5*f3-2.5*f2+1.;
    vec2 w3=.5*(f3-f2);
    vec2 w2=1.-w0-w1-w3;
    vec2 w12=w1+w2;
    tc0=(tc-.5)*invSize;
    tc12=(tc+.5+w2/w12)*invSize;
    tc3=(tc+2.5)*invSize;
    k0123=vec4(w12.x*w0.y,w0.x*w12.y,w12.x*w12.y,w3.x*w12.y);
    k4=w12.x*w3.y;
    float invSum=1./(k0123.x+k0123.y+k0123.z+k0123.w+k4);
    k0123*=invSum;
    k4*=invSum;
}

float sampleCloudTransmittance(vec2 uv) {
    vec2 tc0,tc12,tc3;
    vec4 k;
    float k4;
    cloudCubicCoords(uv,tc0,tc12,tc3,k,k4);
    float s2=textureLod(cloudShade,vec2(tc12.x,tc12.y),0.).r;
    // Exact theorem: outer weights w0, w3 <= 0 everywhere in [0, 1], so when
    // all four central texels are 0 or 1, clamped Catmull-Rom equals s2 exactly.
    if(s2<=0.||s2>=1.)return s2;
    float s0=textureLod(cloudShade,vec2(tc12.x,tc0.y),0.).r;
    float s1=textureLod(cloudShade,vec2(tc0.x,tc12.y),0.).r;
    float s3=textureLod(cloudShade,vec2(tc3.x,tc12.y),0.).r;
    float s4=textureLod(cloudShade,vec2(tc12.x,tc3.y),0.).r;
    return clamp(dot(vec4(s0,s1,s2,s3),k)+s4*k4,0.,1.);
}

vec3 sampleCloudProfile(vec2 uv) {
    vec2 tc0,tc12,tc3;
    vec4 k;
    float k4;
    cloudCubicCoords(uv,tc0,tc12,tc3,k,k4);
    vec3 s2=textureLod(cloudShade,vec2(tc12.x,tc12.y),0.).rgb;
    if(s2.x>=1.)return s2;
    vec3 s0=textureLod(cloudShade,vec2(tc12.x,tc0.y),0.).rgb;
    vec3 s1=textureLod(cloudShade,vec2(tc0.x,tc12.y),0.).rgb;
    vec3 s3=textureLod(cloudShade,vec2(tc3.x,tc12.y),0.).rgb;
    vec3 s4=textureLod(cloudShade,vec2(tc12.x,tc3.y),0.).rgb;
    return clamp(s0*k.x+s1*k.y+s2*k.z+s3*k.w+s4*k4,0.,1.);
}

// XY in eye-relative metres, altitude above sea level. The moving atlas
// is projected onto the cloud base along the solar beam.
float cloudLight(vec2 relativeXY,float height) {
    float z=height-weather.z;
    if(weather.w<=0.||z>=cloudDepth)return 1.;
    vec2 uv=(relativeXY+weather.xy-z*cloudSlope(sun.xyz))/cloudPeriod;
    if(z<=0.)return sampleCloudTransmittance(uv);
    vec3 profile=sampleCloudProfile(uv);
    vec2 bounds=profile.yz/max(1.-profile.x,.001);
    float rising=smoothstep(bounds.x,bounds.y+.002,z/cloudDepth);
    return mix(profile.x,1.,rising);
}

// Levels 1 to 5 of the same atlas hold the slab flux seen from below.
// As the receiver climbs, shrink its footprint on the cloud base. The
// shifted footprint also gives the beam reaching the surroundings.
vec3 cloudAmbient(vec2 relativeXY,float height,out float clearSky,out float groundSun) {
    clearSky=1.;
    groundSun=1.;
    float gap=weather.z-height;
    if(weather.w<=0.||gap<=-cloudDepth)return ambient.rgb;
    vec3 flux=cloudFluxAt(relativeXY,gap);
    vec2 transfer=flux.xy+(1.-flux.y)*cloudGround(flux);
    vec3 response=ambient.rgb*transfer.y+direct.rgb*(max(sun.z,0.)*.318309886*transfer.x);
    float above=smoothstep(0.,cloudDepth,-gap);
    // Multiple returns at the cloud base add unstructured diffuse light.
    // Only the directly visible sky carries the angular moments.
    clearSky=mix(flux.y,1.,above);
    groundSun=mix(flux.z,1.,above);
    return mix(response,ambient.rgb,above);
}

vec3 cloudAmbient(vec2 relativeXY,float height,out float clearSky) {
    float groundSun;
    return cloudAmbient(relativeXY,height,clearSky,groundSun);
}

vec3 cloudAmbient(vec2 relativeXY,float height) {
    float clearSky;
    return cloudAmbient(relativeXY,height,clearSky);
}
