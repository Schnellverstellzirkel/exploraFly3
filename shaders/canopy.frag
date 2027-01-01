#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "bough_atlas.glsl"
#include "bough_radiance.glsl"
#include "stand_light.glsl"
#include "solar.glsl"
layout(binding=3) uniform sampler2DArray surface;
layout(binding=4) uniform sampler2DArray detail;
layout(location=3) flat in float fade;
layout(location=4) flat in uint seed;
layout(location=5) flat in vec4 air;
layout(location=6) in vec3 relative;
layout(location=0) out vec4 hdr;
layout(depth_less) out float gl_FragDepth;
void main(){
    if(fade>0. && standNoise(gl_FragCoord.xy)<fade)discard;
    float u=(boughPack.x&(1u<<20))==0u?standNoise(gl_FragCoord.xy+vec2(19.,31.)):0.;
    BoughHit hit=boughRead(surface,detail,u);
    gl_FragDepth=gl_FragCoord.z*min(1.,boughEye.w/hit.factor);
    vec2 rh=unpackHalf2x16(boughPack.w);
    vec2 axis=unpackSnorm2x16(boughPack.z);
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec3 V=normalize((boughEye.xyz-boughCrown.xyz)*vec3(rh.x,rh.x,.5*rh.y));
    float close=unpackUnorm4x8(boughPack.y).z;
    Botanical b=boughShadeSmooth(hit,V,yaw,rh,close,
                                sunlight.xyz,int(min(seed&3u,1u)));
    if((seed&3u)!=0u&&close>0.&&hit.detail.z>.18){
        float wood=close*smoothstep(.18,.54,hit.detail.z);
        float stem=smoothstep(.54,.91,hit.detail.z);
        float h=.5+.5*hit.z;
        vec3 pine=mix(branchBark(1,h,-.4),branchBark(1,h,-.8),stem);
        vec3 gain=mix(vec3(1.),hardwood(seed&3u,stem)/pine,wood);
        b.beam*=gain;
        b.sky*=gain;
    }
    b.beam*=beamVisibility(observer.xyz+relative*hit.factor,vec3(0.,0.,1.),.10+.16*rh.x);
    hdr=vec4(air.rgb+air.a*woodLight(b.beam,b.sky,seed,.5+.5*hit.z),1.);
}
