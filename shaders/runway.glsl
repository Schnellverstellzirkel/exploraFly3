#ifndef FLY_RUNWAY
#define FLY_RUNWAY
#include "coverage.glsl"
#include "airfield_layout.inc"

layout(binding=12,std430) readonly buffer Markings { vec4 ink[]; };

// Metres across and along the paved surface. The two surveyed strips
// have disjoint domains, including their shoulders.
struct Pavement {
    vec2 local;
    mat2 axes;
    mat2 J;
    vec2 span;
    float halfWidth;
    float extent;
    int strip;
};

Pavement pavementAt(vec2 p,mat2 J){
    bool secondary=p.x<.5*(runway03.x+runway12.x);
    vec4 axis=secondary?runway03:runway12;
    vec2 delta=axis.zw-axis.xy;
    float extent=length(delta);
    vec2 along=delta/extent;
    mat2 axes=mat2(vec2(along.y,-along.x),along);
    mat2 grad=transpose(axes)*J;
    vec2 span=sqrt(grad[0]*grad[0]+grad[1]*grad[1]);
    return Pavement((p-axis.xy)*axes,axes,grad,span,secondary?halfWidth03:halfWidth12,
                     extent,secondary?1:0);
}

float band(float x,float width,float filterWidth){
    float s=max(.00001,filterWidth);
    return clamp((.5*(s+width)-abs(x))/s,0.,min(1.,width/s));
}

// Integral of clamped X along a directed edge over the pixel's Y range.
// Use the implicit line equation in the pixel frame (gradient . uv = c)
// to avoid subtracting two large projected X coordinates near the eye.
float edgeFlux(vec2 ends,float c,vec2 gradient){
    float dy=ends.y-ends.x;
    float d=c-gradient.y*(.5*(ends.x+ends.y));
    return dy*lineArea(sign(gradient.x)*d,abs(gradient*vec2(1.,dy)));
}

// A stroke sweeps two linear edges between its first and last station.
// Integrate over p + J * [-.5,.5]^2. The common full-length case is two
// projected half planes. At corners integrate the entire closed contour.
float sweptArea(vec2 p,vec2 dx,vec2 dy,vec2 stations,vec4 stroke){
    vec2 v=stations-p.y;
    vec2 limits=stroke.xy-p.x-stroke.zw*v.x;
    vec2 left=dx-stroke.z*dy, right=dx-stroke.w*dy;
    float radius=.5*(abs(dy.x)+abs(dy.y));
    if(v.x<=-radius && v.y>=radius)
        return lineArea(limits.y,abs(right))-lineArea(limits.x,abs(left));
    float det=dx.x*dy.y-dx.y*dy.x;
    if(abs(det)<1.e-12)return 0.;
    vec2 l=clamp((left.x*v-dy.x*limits.x)/det,vec2(-.5),vec2(.5));
    vec2 r=clamp((right.x*v-dy.x*limits.y)/det,vec2(-.5),vec2(.5));
    float sides=edgeFlux(r,limits.y,right)-edgeFlux(l,limits.x,left);
    float ends=edgeFlux(vec2(l.x,r.x),v.x,dy)-edgeFlux(vec2(l.y,r.y),v.y,dy);
    return sign(det)*(sides+ends);
}

// White runway paint and yellow taxiway paint have opposite winding.
// Accumulate each separately, including when both lie inside one pixel.
vec2 paintLayers(vec2 p,mat2 J,int strip){
    vec2 dx=vec2(J[0].x,J[1].x),dy=vec2(J[0].y,J[1].y);
    vec2 halfSpan=.5*(abs(J[0])+abs(J[1]));
    vec2 lo=p-halfSpan,hi=p+halfSpan;
    vec4 table=ink[strip];
    ivec2 cells=int(table.x)+ivec2(clamp(vec2(lo.y,hi.y)*table.z,vec2(0.),vec2(table.y)));
    vec4 band0=ink[cells.x];
    if(cells.x==cells.y && (band0.z>hi.x || band0.w<lo.x))return vec2(0.);
    int first=int(band0.x),last=int(ink[cells.y].y);
    vec2 sum=vec2(0.);
    for(int k=first;k<min(last,first+256);k+=2){
        vec4 box=ink[k];
        if(box.w<lo.x || box.z>hi.x || box.y<lo.y || box.x>hi.y)continue;
        float area=sweptArea(p,dx,dy,box.xy,ink[k+1]);
        sum+=max(vec2(area,-area),vec2(0.));
    }
    return clamp(sum,0.,1.);
}

float runwayCoverage(Pavement strip,float offset){
    vec2 p=strip.local,span=strip.span;
    return band(p.x+offset,2.*strip.halfWidth,span.x)*
           band(p.y-.5*strip.extent,strip.extent,span.y);
}
#endif
