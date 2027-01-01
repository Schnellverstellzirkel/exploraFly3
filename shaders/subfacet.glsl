// Differentiate a biquadratic B-spline on the 2.5 m control lattice.
// The gradient agrees across the 40 m storage boundaries, including where
// an individual point belongs to a different sparse page from the other eight.
vec3 facetBasis(float p) {
    return vec3(.5*(p-.5)*(p-.5),.75-p*p,.5*(p+.5)*(p+.5));
}
vec3 facetDerivative(float p) {
    return vec3(p-.5,-2.*p,p+.5);
}
vec4 facetFrame(mat3 z,mat3 confidence,vec2 f,vec3 broad,float fade) {
    vec3 bx=facetBasis(f.x),by=facetBasis(f.y);
    vec2 gradient=vec2(dot(z*facetDerivative(f.x),by),dot(z*bx,facetDerivative(f.y)));
    vec3 local=normalize(vec3(-gradient,grid.eye.w*.25));
    float w=clamp(dot(confidence*bx,by)*fade,0.,1.);
    return vec4(normalize(mix(broad,local,w)),w);
}

#ifdef RECENT_GRADES
layout(binding=39,r32ui) uniform readonly uimage2D recent;
vec4 residentFacet(vec2 f, vec2 centre,vec3 broad,float fade,float span){
    ivec2 mask=ivec2(int(span)-1);
    ivec2 lo=ivec2(centre)-1;
    mat3 levels,confidence;
    for(int i=0;i<3;i++){
        for(int j=0;j<3;j++){
            uint w=imageLoad(recent,(lo+ivec2(i,j))&mask).x;
            levels[i][j]=float(int(w)>>4)*(1./32768.);
            confidence[i][j]=float(w&15u)*(1./15.);
        }
    }
    return facetFrame(levels,confidence,f,broad,fade);
}
#endif
vec4 subfacet(vec2 cell,vec3 broad,float pitch) {
    float fade=1.-smoothstep(1.4,6.,pitch);
    if(fade==0.)return vec4(broad,0.);
    vec2 samplePoint=cell*4.;
    vec2 centre=floor(samplePoint+.5);
#ifdef RECENT_GRADES
    float span=float(imageSize(recent).x);
    vec2 low=centre-grid.anchor.xy*4.+.5*span;
    if(all(greaterThanEqual(low,vec2(1.)))&&all(lessThan(low,vec2(span-1.))))
        return residentFacet(samplePoint-centre,centre,broad,fade,span);
#endif
    uvec2 first=uvec2(ivec2(centre)-1);
    uint base=gradePage(first);
    bvec2 split=greaterThanEqual(first&15u,uvec2(14u));
    if(base==0u&&!any(split))return vec4(broad,0.);
    uint east=split.x?gradePage(first+uvec2(2,0)):base;
    uint north=split.y?gradePage(first+uvec2(0,2)):base;
    uint farPage=all(split)?gradePage(first+2u):(split.y?north:east);
    if((base|east|north|farPage)==0u)return vec4(broad,0.);
    mat3 z,confidence;
    for(uint x=0u;x<3u;++x) {
        for(uint y=0u;y<3u;++y) {
            uvec2 p=first+uvec2(x,y);
            bvec2 next=notEqual(p>>4u,first>>4u);
            uint page=next.y?(next.x?farPage:north):(next.x?east:base);
            uint h=gradePoint(page,p);
            // Quarter-cell positions are exact filter phases on the height grid.
            z[x][y]=filteredElevation(heights,grid,vec2(p)*.25)
                     +float(bitfieldExtract(int(h),4,12))*(1./128.);
            confidence[x][y]=float(h&15u)*(1./15.);
        }
    }
    vec2 f=samplePoint-centre;
    return facetFrame(z,confidence,f,broad,fade);
}
