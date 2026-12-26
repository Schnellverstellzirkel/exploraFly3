#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
layout(binding=1) uniform sampler2D strips;
layout(location=0) in vec3 tint;
layout(location=1) in vec3 beam;
layout(location=2) in vec3 sky;
layout(location=3) flat in vec2 stand;
layout(location=0) out vec4 signal;
void main(){
    vec4 texel=texture(strips,tint.xy);
    if(texel.a<branchCut) discard;
    vec3 y=vec3(.2126,.7152,.0722)*branchTint(texel,tint.z);
    signal=vec4(dot(y,beam),dot(y,sky),stand);
}
