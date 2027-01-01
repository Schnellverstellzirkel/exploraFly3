#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
layout(binding=2) uniform sampler2D strips;
layout(location=0) in vec2 uv;
layout(location=1) flat in float tint;
void main(){
    // Opaque trunk bark is sampled in a 3D frame in the eye pass.
    float coverage=texture(strips,uv).a;
    if(tint>=-.5 && coverage<branchCut)discard;
}
