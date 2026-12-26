#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "bough_atlas.glsl"
layout(binding=10) uniform sampler2DArray boughSurface;
layout(binding=11) uniform sampler2DArray boughDetail;
void main(){
    BoughHit hit=boughReadShadow(boughSurface,boughDetail);
    gl_FragDepth=clamp(gl_FragCoord.z+(1.-hit.factor)*(1024.*groveX.w),0.,1.);
}
