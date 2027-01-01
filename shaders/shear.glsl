// Both the geometry and differential use a single texture and the same
// periodic phases. The wrap is local to each 256-row half, with gutters.
layout(binding=JOINT_BINDING) uniform sampler2D slips;
#include "fracture_axes.glsl"
const vec2 rockU=slipU.xy,rockV=slipV.xy;
const vec2 dualU=vec2(rockV.y,-rockV.x)/(rockU.x*rockV.y-rockU.y*rockV.x);
const vec2 dualV=vec2(-rockU.y,rockU.x)/(rockU.x*rockV.y-rockU.y*rockV.x);
vec4 slipTexel(vec2 t,int k) {
    return 4.*textureLod(slips,vec2((t.x+.5)*(1./256.),
                     (mod(t.y,256.)+1.5+float(k)*258.)*(1./516.)),0.);
}
vec2 slipPhase(float q,float z,int k) {
    return k==0 ? vec2(q+slipU.z*z,.787*z-.616*q) :
                  vec2(q+slipV.z*z,.898794046*z-.433854129*q);
}
