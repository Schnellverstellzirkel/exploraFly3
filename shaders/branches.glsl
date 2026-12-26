#ifndef FLY_BRANCHES_GLSL
#define FLY_BRANCHES_GLSL
// Matches fly::branches::Vertex. The normal is a bent direction for leaf
// clusters and a geometric normal for stems. Rotate it by the instance yaw.
struct BranchVertex {
    vec3 point, normal;
    vec2 uv;
    float sky, slope, tint;
};

BranchVertex unpackBranch(uvec4 v) {
    vec3 p=vec3(unpackSnorm2x16(v.x),unpackSnorm2x16(v.y).x)*vec3(1.5,1.5,1.125);
    vec4 n=unpackSnorm4x8(v.z);
    vec2 light=unpackUnorm4x8(v.y).zw;
    float slope=n.w<0. ? (light.y-.5)*(8./3.) : light.y*1.5;
    return BranchVertex(p,n.xyz,unpackUnorm2x16(v.w),light.x,slope,n.w);
}

// A ray traversing the stretched tree maps back to the template by
// inverse scaling. Use this direction for internal visibility only.
vec3 branchRay(vec3 sunDirection,uint species,float radius,float height) {
    float reference=species==0u ? 2.35 : species==1u ? 2.45 : 2.80;
    return normalize(sunDirection*vec3(vec2(reference*height),16.*radius));
}

// The upper hemisphere mean of z³ is one quarter. Curvature captures
// the larger optical thickness along the length of an upright crown.
// Use a unit sun direction in the same frame as the normal.
float branchSun(BranchVertex b,vec3 sunDirection) {
    float z=sunDirection.z;
    sunDirection.z=z*z*z-.25;
    float gradient=b.tint<0. ? sunDirection.z : dot(b.normal,sunDirection);
    return clamp(b.sky+b.slope*gradient,0.,1.);
}

// One trilinear lookup from an RGBA8_UNORM atlas. Coverage is compensated
// in the atlas, so clipping is deterministic across projections and frames.
const float branchCut=.5;
vec3 branchTint(vec4 texel,float tint) {
    float scale=tint<0.&&tint>-.5? -2.*tint:abs(tint);
    return texel.rgb*(2.5*scale);
}

// D65 linear sRGB from the measured Estonian bark spectra. See
// research/branches and research/botanics. Tint distinguishes woody limbs
// from stems. The Finnish measurements show the strongest vertical red
// gradient in pine, and a darker basal section in mature birch.
vec3 branchBark(int species,float relativeHeight,float tint) {
    bool stem=tint<-.5;
    float basal=1.-smoothstep(.04,.31,relativeHeight);
    if(species==2)
        return stem?vec3(.4353,.4066,.3568)*(1.-.33*basal):vec3(.1113,.0916,.0706);
    if(species==1)
        return stem?vec3(.2185,.1359,.0867)*(1.-vec3(.32,.13,.01)*basal)
                   :vec3(.2443,.1399,.0781);
    return stem?vec3(.1558,.1380,.1155):vec3(.1295,.0794,.0434);
}
#endif
