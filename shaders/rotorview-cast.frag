#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "rotorview.glsl"
layout(location=0) in vec3 localPos;
layout(location=4) flat in int material;
layout(depth_less) out float gl_FragDepth;

void main(){
    float hand=sign(float(material));
    vec3 p=localPos-vec3(0.,hubY(hand),0.);
    vec3 d=-transpose(bodyAxes())*sun.xyz;
    float travel=max(.00001,shutterAngle());
    Trace h=sweepBlade(p,d,hand,travel,-.0001,false);
    // Both layers use the same shutter time in one light-map texel.
    // The rank-1 sequence minimizes variance under our PCF kernels.
    uvec2 cell=uvec2(gl_FragCoord.xy);
    uint rank=(115u*cell.x+81u*cell.y)%257u;
    float t=((float(rank)+.5)/257.-.5)*travel;
    float width=h.angle.y-h.angle.x;
    float local=mod(t-h.angle.x,period);
    if(local>=width)discard;
    // At a grazing angle several blades can intercept one light ray.
    // Keep the crossing nearest the sun at this texel's shutter instant.
    if(h.depth.x>h.depth.y)local=width-mod(width-local,period);
    float distance=mix(h.depth.x,h.depth.y,local/width);
    gl_FragDepth=max(0.,gl_FragCoord.z-max(0.,distance)*lightX.w);
}
