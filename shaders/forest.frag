#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "bough_atlas.glsl"
layout(binding=10) uniform sampler2D boughSurface;
layout(binding=11) uniform sampler2D boughDetail;
layout(location=0) out vec4 color;
layout(depth_less) out float gl_FragDepth;
void main(){
    BoughHit hit=boughRead(boughSurface,boughDetail);
    gl_FragDepth=gl_FragCoord.z*min(1.,boughNearFactor(boughTile.w,boughView.w)/hit.factor);
    Botanical b=boughShade(hit,normalize(-boughPosition),sun.xyz);
    color=forestLight(boughPosition*hit.factor,b.beam,b.sky);
}
