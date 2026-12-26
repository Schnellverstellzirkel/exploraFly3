#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
layout(binding=2) uniform sampler2D strips;
layout(location=0) in vec4 details;
layout(location=1) in vec3 radiance;
layout(location=0) out vec4 color;
void main() {
    vec4 texel=texture(strips,details.xy);
    if(texel.a<branchCut) discard;
    vec3 linearColor=radiance*branchTint(texel,details.z);
    color=vec4(sqrt(clamp(linearColor,0.,1.)),1.);
}
