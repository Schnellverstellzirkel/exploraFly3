#version 460
#extension GL_GOOGLE_include_directive : require
#include "stem.glsl"
layout(std430,binding=0) readonly buffer Stand { uvec4 sites[]; };
layout(location=0) out vec2 local;
layout(location=1) flat out vec3 tree;
void main(){
    uvec4 site=sites[gl_InstanceIndex];
    uvec2 word=site.zw;
    uint seed=stemSeed(stemXY(word.x));
    uint kind=stemKind(word.x);
    float r=float(word.y>>24)*(1./32.);
    // Supply a local, radial kernel for each real crown. Accumulate
    // needle and leaf mass separately from contact and root competition.
    tree=vec3(r,stemRadius(r,seed),float(kind==2u));
    const vec2 quad[6]=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
    local=quad[gl_VertexIndex]*(1.79*r+.6);
    gl_Position=vec4((uintBitsToFloat(site.xy)+local)/40.,.5,1.);
}
