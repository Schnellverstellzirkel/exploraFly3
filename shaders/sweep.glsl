#define SWEEP_CONSTANT(name,value) const float name=value;
#include "../engine/sweep.inc"
#undef SWEEP_CONSTANT

void wingSweep(float deployment,int part,inout vec3 p,inout vec3 n,inout vec3 transfer) {
    float x=abs(p.x);
    if(deployment<=0.||p.y<=sweepCutoff||(part!=19&&x<=sweepStart))return;
    float side=sign(p.x);
    const float inverseSpan=1./(sweepEnd-sweepStart);
    float t=(part==19||part==10||part==11)?1.:min((x-sweepStart)*inverseSpan,1.);
    float gain=-radians(sweepDegrees)*deployment;
    float angle=side*gain*t*t*(3.-2.*t);
    vec2 pivot=vec2(side*sweepPivotX,sweepPivotY);
    vec2 q=p.xy-pivot;
    float c=cos(angle),s=sin(angle);
    mat2 r=mat2(c,s,-s,c);
    p.xy=pivot+r*q;
    // dP/dp = R (I + w e_x^T). Only the x component changes
    // under the inverse transpose before the final rotation.
    if(t<1.){
        vec2 w=(6.*gain*inverseSpan*t*(1.-t))*vec2(-q.y,q.x);
        n.x=(n.x-w.y*n.y)/(1.+w.x);
        n=normalize(n);
    }
    n.xy=r*n.xy;
    transfer.xy=r*transfer.xy;
}
