#version 460
#extension GL_GOOGLE_include_directive : require
#include "bough_atlas.glsl"
#include "bough_radiance.glsl"
layout(binding=2) uniform sampler2D strips;
layout(binding=3) uniform sampler2DArray surface;
layout(binding=4) uniform sampler2DArray detail;
layout(push_constant) uniform View { vec4 right,up,forward,eye,sun,config; };
layout(location=5) in vec3 bright;
layout(location=6) in vec3 details;
layout(location=0) out vec4 color;
void main() {
    vec3 shade;
    gl_FragDepth=gl_FragCoord.z;
    if(config.x<.5) {
        vec4 leaf=texture(strips,details.xy);
        if(leaf.a<branchCut)discard;
        shade=branchTint(leaf,details.z)*bright;
    }else if(config.x==4.) {
        float uv2=dot(boughCrown.xyz,boughCrown.xyz);
        vec3 e=boughEye.xyz;
        float d2=dot(e,e);
        float det=d2*(1.-uv2)+uv2;
        if(det<=0.)discard;
        float t=(uv2+sqrt(det))/(d2+uv2);
        vec3 q=mix(boughCrown.xyz,e,t);
        if(eye.w>0.)gl_FragDepth=gl_FragCoord.z/(1.-t);
        vec3 axis=unpackHalf2x16(boughPack.w).xxy;
        vec3 n=normalize(q/axis);
        vec3 V=eye.w>0.?normalize((e-q)*axis):-forward.xyz;
        float top=.5+.5*q.z;
        Botanical b=botanicsCrown(n,V,sun.xyz,boughPack.x,.26+.74*top,top);
        shade=vec3(1.95,1.9,1.8)*b.beam+vec3(.375,.445,.55)*b.sky;
    }else{
        float noise=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy)+vec2(19.,31.),
                                              vec2(.06711056,.00583715))));
        BoughHit hit=boughRead(surface,detail,noise,true);
        if(eye.w>0.)gl_FragDepth=gl_FragCoord.z/hit.factor;
        vec2 axis=unpackSnorm2x16(boughPack.z);
        mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
        vec2 rh=unpackHalf2x16(boughPack.w);
        vec3 V=normalize((boughEye.xyz-boughCrown.xyz)*vec3(rh.x,rh.x,.5*rh.y));
        float w=unpackUnorm4x8(boughPack.y).z;
        int kind=int((boughPack.x>>18)&3u);
        Botanical b=boughShadeSmooth(hit,V,yaw,rh,w,sun.xyz,kind);
        shade=vec3(1.95,1.9,1.8)*b.beam+vec3(.375,.445,.55)*b.sky;
    }
    color=vec4(sqrt(clamp(shade,0.,1.)),1.);
}
