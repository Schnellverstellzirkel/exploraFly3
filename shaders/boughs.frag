#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "branches.glsl"
#include "foliage.glsl"

layout(binding=9) uniform sampler2D strips;
layout(location=0) in vec4 details;
layout(location=2) in vec3 sunlightTerm;
layout(location=3) in vec3 domeTerm;
layout(location=4) flat in float treeFade;
layout(location=0) out vec4 color;

#include "cambium.glsl"
void main() {
    float pitch=max(length(dFdx(sunlightTerm)),length(dFdy(sunlightTerm)));
    vec4 texel=texture(strips,details.xy);
    if(treeFade!=0.) {
        float ign=forestDither(gl_FragCoord.xy);
        if(treeFade>0.?(ign<treeFade):(ign>=-treeFade))discard;
    }
    if(details.z< -1.5){
        color=trunkResponse(sunlightTerm,domeTerm,details,pitch);
        return;
    }
    if(texel.a<branchCut)discard;
    vec3 tint=branchTint(texel,details.z);
    color=vec4(packFoliage(sunlightTerm*tint),packFoliage(domeTerm*tint));
}
