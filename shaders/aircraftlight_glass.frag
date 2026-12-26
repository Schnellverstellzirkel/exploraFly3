#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "aircraftlight_sheet.glsl"
layout(location=0) in vec3 outward;
layout(location=1) flat in int laminated;
layout(location=0) out vec2 transfer;
void main(){
    float cosine=clamp(abs(dot(normalize(outward),sun.xyz)),0.,1.);
    float opacity=1.-canopySheet(cosine,laminated!=0).y;
    transfer=opacity*vec2(1.,gl_FragCoord.z);
}
