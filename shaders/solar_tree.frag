#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#include "solar.glsl"
#include "bough_atlas.glsl"
layout(binding=1) uniform sampler2DArray atlas;
layout(binding=2) uniform sampler2DArray detail;
void main(){
    BoughHit hit=boughReadShadow(atlas,detail);
    gl_FragDepth=clamp(gl_FragCoord.z+(1.-hit.factor)*(1024.*light.z/solarRange),0.,1.);
}
