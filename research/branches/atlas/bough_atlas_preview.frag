#version 460
#extension GL_GOOGLE_include_directive : require
#include "bough_atlas.glsl"
layout(binding=2) uniform sampler2D strips;
layout(binding=3) uniform sampler2D surface;
layout(binding=4) uniform sampler2D detail;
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
        float uv2=dot(boughPlane,boughPlane);
        vec3 e=boughView.xyz;
        float d2=dot(e,e);
        float det=d2*(1.-uv2)+uv2;
        if(det<=0.)discard;
        float t=(uv2+sqrt(det))/(d2+uv2);
        vec3 q=mix(boughPlane,e,t);
        if(eye.w>0.)gl_FragDepth=gl_FragCoord.z/(1.-t);
        vec3 n=normalize(q*boughTree.xyz);
        vec3 V=eye.w>0.?normalize(-boughPosition):-forward.xyz;
        float top=.5+.5*q.z;
        Botanical b=botanicsCrown(n,V,sun.xyz,uint(boughTree.w),.26+.74*top,top);
        shade=vec3(1.95,1.9,1.8)*b.beam+vec3(.375,.445,.55)*b.sky;
    }else{
        BoughHit hit=boughRead(surface,detail);
        if(eye.w>0.)gl_FragDepth=gl_FragCoord.z/hit.factor;
        vec3 V=eye.w>0.?normalize(-boughPosition):-forward.xyz;
        Botanical b=boughShade(hit,V,sun.xyz);
        shade=vec3(1.95,1.9,1.8)*b.beam+vec3(.375,.445,.55)*b.sky;
    }
    color=vec4(sqrt(clamp(shade,0.,1.)),1.);
}
