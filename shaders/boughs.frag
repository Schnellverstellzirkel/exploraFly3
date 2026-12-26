#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "branches.glsl"

layout(binding=9) uniform sampler2D strips;
layout(location=0) in vec3 details;
layout(location=1) in vec3 relative;
layout(location=2) in vec3 sunlightTerm;
layout(location=3) in vec3 domeTerm;
layout(location=4) flat in float treeFade;
layout(location=0) out vec4 color;

void main() {
    if(treeFade!=0.) {
        float ign=forestDither(gl_FragCoord.xy);
        if(treeFade>0.?(ign<treeFade):(ign>=-treeFade))discard;
    }
    vec4 texel=texture(strips,details.xy);
    if(texel.a<branchCut)discard;
    vec3 tint=branchTint(texel,details.z);
    color=forestLight(relative,sunlightTerm*tint,domeTerm*tint);
}
