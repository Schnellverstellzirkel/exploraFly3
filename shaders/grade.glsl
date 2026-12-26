// Sparse 40 m earthwork pages. Coordinates are absolute atlas samples.
// Coarse edits are already part of heights. The residual vanishes at those
// anchors so all levels and every neighbouring patch share the same edge.
#ifndef FLY_GRADE
#define FLY_GRADE
layout(std430,binding=GRADE_BINDING) readonly restrict buffer Earthworks {
    uint gradeWords[];
};
uint gradeHalf(uint base,uint index) {
    return bitfieldExtract(gradeWords[base+(index>>1u)],int(index&1u)*16,16);
}
uint gradePage(uvec2 p) {
    if(any(greaterThanEqual(p,uvec2(65536u))))return 0u;
    uint tile=gradeWords[(p.y>>14u)*4u+(p.x>>14u)];
    if(tile==0u)return 0u;
    uvec2 q=(p>>4u)&1023u;
    uint page=gradeHalf(tile,q.y*1024u+q.x);
    return page==0u?0u:tile+524288u+(page-1u)*128u;
}
uint gradePoint(uint page,uvec2 p) {
    return page==0u?0u:gradeHalf(page,(p.y&15u)*16u+(p.x&15u));
}
uvec4 gradeQuad(uvec2 p,uint page) {
    uvec2 a=p+uvec2(1,0),b=p+uvec2(0,1),c=p+1u;
    bvec2 outOfPage=equal(p&15u,uvec2(15u));
    return uvec4(gradePoint(page,p),
                 gradePoint(outOfPage.x?gradePage(a):page,a),
                 gradePoint(outOfPage.y?gradePage(b):page,b),
                 gradePoint(any(outOfPage)?gradePage(c):page,c));
}
// Return correction and restoration of the linear base at this location.
// Most vertices are unmorphed, with one control to fetch on an active page.
vec2 gradeAt(vec2 cell) {
    vec2 gridPoint=cell*4.;
    uvec2 p=uvec2(ivec2(floor(gridPoint)));
    uint page=gradePage(p);
    vec2 f=fract(gridPoint);
    if(all(equal(f,vec2(0.)))) {
        uint h=gradePoint(page,p);
        return vec2(bitfieldExtract(int(h),4,12),int(h&15u))*vec2(1./128.,1./15.);
    }
    if(page==0u&&all(lessThan(p&15u,uvec2(15u))))return vec2(0);
    uvec4 h=gradeQuad(p,page);
    vec4 k=vec4((1.-f.x)*(1.-f.y),f.x*(1.-f.y),(1.-f.x)*f.y,f.x*f.y);
    return vec2(dot(k,vec4(bitfieldExtract(ivec4(h),4,12))),dot(k,vec4(h&15u)))*vec2(1./128.,1./15.);
}
vec3 gradedSurface(sampler2D heights,GridFrame grid,vec2 cell,vec3 source) {
    uvec2 p=uvec2(ivec2(floor(cell*4.)));
    uint page=gradePage(p);
    if(page==0u&&all(lessThan(p&15u,uvec2(15u))))return source;
    uvec4 h=gradeQuad(p,page);
    if(all(equal(h,uvec4(0))))return source;
    vec2 f=fract(cell*4.);
    vec3 rate=vec3(1.,4./grid.eye.w,4./grid.eye.w);
    vec3 delta=erosionBilinear(vec4(bitfieldExtract(ivec4(h),4,12)),f)*rate*(1./128.);
    vec3 weight=erosionBilinear(vec4(h&15u),f)*rate*(1./15.);
    vec4 corners=textureGather(heights,(floor(cell)+1.)*grid.anchor.zw,0);
    vec3 base=erosionBilinear(roundEven(corners.wzxy*65535.)*(1./16.)-128.,fract(cell));
    base.yz/=grid.eye.w;
    base+=delta;
    return mix(source,base,weight.x)+vec3(0.,weight.yz)*(base.x-source.x);
}
#endif
