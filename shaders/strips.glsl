struct Packet {
    uint count, instances, first, base, start;
};
struct Triangle { vec4 a,b,c; };

// Camera bin starts in 8-byte records. The four-million-triangle limit
// bounds counts at levels 2..5. Reserve extra level-4 room for the fixed
// mesh oracle. After those bins come two records per patch node, then
// levels 1 and 0 growing towards each other in the remaining space.
const uint binStart[7]=uint[](0u,0u,0u,262144u,327680u,393216u,397312u);
const uint shadowLimit=262144u;
layout(std430,binding=STRIPS) STRIPS_ACCESS buffer Stream {
    Packet command[7];
    uint allocated;
    uint shadowLevel;
    uint beginOne;
    uint padding[2];
    uvec2 payload[];
};

vec4 readPoint(uint k){
    return uintBitsToFloat(uvec4(payload[k],payload[k+1u]));
}
uint pointOffset(uint i){
    return binStart[6]+2u*i;
}
vec4 readCorner(uint base,uint offset){
    uint i=base+(offset&1u)+17u*((offset>>1u)&1u);
    return readPoint(pointOffset(i));
}
vec4 knotAt(vec4 a,vec4 b,int i,int count){
    precise vec4 p=a+(b-a)*(float(i)/float(count));
    return i==count?b:p;
}

Triangle loadStrip(int level,uint i){
    uint k=level==0?uint(payload.length())-1u-i:(level==1?beginOne:binStart[level])+i;
    uvec2 code=payload[k];
    // Word 0 gives the square, three 2-bit corners and the traversal flags.
    uint base=code.x>>9u;
    vec4 a=readCorner(base,code.x);
    vec4 b=readCorner(base,code.x>>2u);
    vec4 c=readCorner(base,code.x>>4u);
    bool flip=(code.x&64u)!=0u, left=(code.x&128u)!=0u, rightBC=(code.x&256u)!=0u;
    // Word 1 stores exact counts and indices. The splitter limits their
    // sum of edge counts to 196. AC always runs uphill. The other edge
    // can run downhill after promotion, so interpolate from its low end.
    int nl=int(code.y&255u),nr=int((code.y>>8u)&255u);
    int il=int((code.y>>16u)&255u),ir=int(code.y>>24u);
    vec4 u=rightBC?b:a,v=rightBC?c:b;
    int direction=1;
    if(u.z>v.z){ vec4 t=u;u=v;v=t;ir=nr-ir;direction=-1; }
    precise vec4 l=a+(c-a)*(float(il)/float(nl));
    vec4 r=knotAt(u,v,ir,nr);
    vec4 q=knotAt(left?a:u,left?c:v,left?il+1:ir+direction,left?nl:nr);
    return Triangle(l,flip?q:r,flip?r:q);
}
