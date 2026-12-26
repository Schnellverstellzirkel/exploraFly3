#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "rotorview.glsl"
layout(location=0) in vec3 localPos;
layout(location=4) flat in int material;
layout(depth_less) out float gl_FragDepth;

// Near the shaft axis, the light projection changes little over the
// blade's thickness. A single projected support lookup suffices if the
// shear stays within one third of the aperture sweep at the blade root.
Trace lightBlade(vec3 p,vec3 d,float hand,float travel) {
    vec2 v=d.xz/max(.001,abs(d.y));
    if(abs(d.y)<.95 || length(v)*halfDepth>.35*travel*rotorRootRadius)
        return sweepBlade(p,d,hand,travel,-.0001,false);
    v*=sign(d.y);
    vec2 q=p.xz-v*p.y;
    float r=length(q);
    if(r<.001||r>propEdge+.001)return emptyTrace;
    float b=hand*dot(v,vec2(q.y,-q.x))/r;
    vec4 projected=supports(r,b);
    float centre=wrapBlade(hand*(atan(q.x,q.y+1.e-10)-phaseAt(hand)));
    return Trace(centre-projected.yx,(projected.wz-p.y)/d.y);
}

void main(){
    float hand=sign(float(material));
    vec3 p=localPos-vec3(0.,hubY(hand),0.);
    vec3 d=-transpose(bodyAxes())*sun.xyz;
    float travel=max(.00001,shutterAngle());
    Trace h=lightBlade(p,d,hand,travel);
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
