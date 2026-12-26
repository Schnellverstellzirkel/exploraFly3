#ifndef FLY_LANES_GLSL
#define FLY_LANES_GLSL
#ifndef LANES_BINDING
#ifdef MIRRORED
#define LANES_BINDING 21
#else
#define LANES_BINDING 26
#endif
#endif

// Cell origins are in island metres from the south-west height vertex.
// One parent mask rejects empty 32 m cells before the second dependent read.
layout(std430,binding=LANES_BINDING) readonly restrict buffer LaneIndex {
    uvec2 lanes[];
};

uint laneHeader(int region,vec2 p) {
    if(uint(region)>1u || any(lessThan(p,vec2(0.))) || any(greaterThanEqual(p,vec2(40960.))))return 0u;
    uvec2 cell=uvec2(p); // keep the page math in whole metres
    cell>>=5u;
    uint root=(uint(region)*320u+(cell.y>>2u))*320u+(cell.x>>2u);
    uint page=lanes[root>>1u][root&1u];
    uint slot=(cell.y&3u)*4u+(cell.x&3u);
    if((page&(65536u<<slot))==0u)return 0u;
    return lanes[102400u+(page&65535u)*8u+(slot>>1u)][slot&1u];
}

uint laneKind(uvec2 segment) {
    return (segment.x>>30u)|((segment.y>>29u)&4u);
}
float laneRadius(uvec2 segment) {
    return float((segment.x>>22u)&255u)*.025;
}
vec4 laneEnds(uvec2 segment) {
    return vec4(segment&2047u,(segment>>11u)&2047u).xzyw*(1./32.)-16.;
}

// The same geometry is reused by ecological clearance queries. Return a
// conservative support bound when no road overlaps this cell's guard area.
float laneNearest(uint header,vec2 q,bool dryOnly,out uvec2 best) {
    float gap=6.6;
    best=uvec2(0u);
    float axis=1.e6;
    bool paved=false;
    uint base=header>>8u;
    for(uint i=0u;i<(header&255u);++i) {
        uvec2 segment=lanes[base+i];
        vec4 ab=laneEnds(segment);
        vec2 v=ab.zw-ab.xy;
        vec2 r=q-ab.xy;
        float t=clamp(dot(r,v)/max(dot(v,v),.0001),0.,1.);
        float centre=length(r-v*t);
        float d=centre-laneRadius(segment);
        bool hard=(laneKind(segment)&6u)==4u;
        // A wider span's circular cap must not take over a neighbouring
        // centreline sample. Clearance queries still union exact footprints.
        bool closer=dryOnly ? (d<gap && laneKind(segment)<6u)
                            : (hard&&paved ? centre<axis : d<gap);
        axis=closer?centre:axis;
        paved=closer?hard:paved;
        best=closer?segment:best;
        gap=closer?d:gap;
    }
    return gap;
}

float laneClearance(int region,vec2 p) {
    uint header=laneHeader(region,p);
    if(header==0u)return 6.;
    uvec2 best;
    return min(6.,laneNearest(header,mod(p,32.),true,best));
}

// Exact box-filter integral for a straight strip in the local tangent plane.
// Projecting a pixel onto a line normal yields the sum of two independent
// uniform variates. The CDF has two quadratic tails and a linear centre.
struct LaneFilter {
    float halfSpan;
    float minor;
    float invArea2;
};
LaneFilter laneFilter(vec2 spans) {
    spans=max(abs(spans),vec2(.0001));
    float h=.5*(spans.x+spans.y);
    spans*=min(1.,6./h);
    return LaneFilter(min(h,6.),min(spans.x,spans.y),.5/(spans.x*spans.y));
}

float laneStrip(LaneFilter f,float d,float r) {
    vec2 x=vec2(d+r,d-r);
    vec2 s=max(f.halfSpan-abs(x),vec2(0.));
    vec2 m=min(s,vec2(f.minor));
    vec2 tail=m*(2.*s-m)*f.invArea2;
    vec2 cdf=mix(tail,1.-tail,greaterThanEqual(x,vec2(0.)));
    return clamp(cdf.x-cdf.y,0.,1.);
}
#endif
