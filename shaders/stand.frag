#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "stand_light.glsl"
layout(binding=4) uniform sampler2D strips;
layout(location=0) in vec3 detail;
layout(location=1) in vec3 light;
layout(location=2) flat in float fade;
layout(location=3) in vec4 air;
layout(location=0) out vec4 hdr;
void main(){
    vec4 texel=texture(strips,detail.xy);
    if(texel.a<branchCut)discard;
    if(fade!=0.){
        float u=standNoise(gl_FragCoord.xy);
        if(fade>0.?u<fade:u>=-fade)discard;
    }
    hdr=vec4(air.rgb+air.a*light*branchTint(texel,detail.z),1.);
}
