// Differentiate a biquadratic B-spline on the 2.5 m control lattice.
// The gradient agrees across the 40 m storage boundaries, including where
// an individual point belongs to a different sparse page from the other eight.
vec3 facetBasis(float p) {
    return vec3(.5*(p-.5)*(p-.5),.75-p*p,.5*(p+.5)*(p+.5));
}
vec3 facetDerivative(float p) {
    return vec3(p-.5,-2.*p,p+.5);
}
vec4 subfacet(vec2 cell,vec3 broad,float pitch) {
    float fade=1.-smoothstep(1.4,6.,pitch);
    if(fade==0.)return vec4(broad,0.);
    vec2 samplePoint=cell*4.;
    vec2 centre=floor(samplePoint+.5);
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
    vec3 bx=facetBasis(f.x),by=facetBasis(f.y);
    vec2 gradient=vec2(dot(z*facetDerivative(f.x),by),dot(z*bx,facetDerivative(f.y)));
    vec3 local=normalize(vec3(-gradient,grid.eye.w*.25));
    float w=clamp(dot(confidence*bx,by)*fade,0.,1.);
    return vec4(normalize(mix(broad,local,w)),w);
}
