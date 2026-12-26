#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "bough_atlas_axes.glsl"
layout(binding=1) uniform sampler2D strips;
layout(location=0) in vec3 details;
layout(location=1) in vec4 gradient;
layout(location=2) in vec2 location;
layout(location=0) out uvec2 hit;
void main(){
    vec4 leaf=texture(strips,details.xy);
    if(leaf.a<branchCut||any(greaterThan(abs(location),boughSpan))) discard;
    float wood=details.z<-.5?1.:(details.z<0.?.5:0.);
    float tint=dot(branchTint(leaf,details.z),vec3(.2126,.7152,.0722));
    hit.x=packUnorm4x8(vec4(.5+.5*gradient.xy,gradient.w,1.));
    hit.y=packUnorm4x8(vec4(.5+.5*gradient.z,gl_FragCoord.z,wood,.5*tint));
}
