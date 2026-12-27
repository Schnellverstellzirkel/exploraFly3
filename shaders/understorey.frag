#version 460
#extension GL_GOOGLE_include_directive : require
#include "foliage.glsl"
layout(location=0) in vec3 beam;
layout(location=1) in vec3 diffuse;
layout(location=2) in vec2 leaf;
layout(location=0) out vec4 color;
void main(){
    // Analytically integrate the vein over the footprint. Width and
    // contrast both decrease towards the tip.
    float halfWidth=.035-.022*leaf.y;
    float footprint=max(.012,.5*fwidth(leaf.x));
    float side=abs(leaf.x);
    float mid=max(0.,min(side+footprint,halfWidth)-max(side-footprint,-halfWidth))/(2.*footprint);
    vec3 tissue=1.+vec3(.77,.43,.16)*mid;
    color=vec4(packFoliage(beam*tissue),packFoliage(diffuse*tissue));
}
