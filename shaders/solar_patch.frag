#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#include "solar.glsl"
#include "mesh_cloth.glsl"
layout(location=0) in vec4 cloth;
layout(location=1) flat in vec3 normal;
void main(){
    if(normal==vec3(0.))return;
    float cover=meshCoverage(cloth,normalize(normal),light.xyz);
    // Ordered coverage in the fixed solar chart. A 4x4 capture has
    // all sixteen ranks per output texel. Each 2x2 quadrant contains
    // one sample per quartile on devices with smaller depth images.
    uvec2 p=uvec2(gl_FragCoord.xy);
    uint xy=p.x^p.y;
    uint rank=8u*(xy&1u)+4u*(p.y&1u)+(xy&2u)+((p.y>>1)&1u);
    if(cover<(float(rank)+.5)/16.)discard;
}
