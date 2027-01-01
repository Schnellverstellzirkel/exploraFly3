// Mean irradiance over the entire tile, including the unresolved tail.
const float jointMean=206./255.;
const float talusMean=.824;

#ifndef MIRRORED
// The original loose debris occupies layer zero, joint transport layer one.
vec4 talusSample(vec2 uv,float lod) {
    return textureLod(geologyBlocks,vec3(uv,0.),lod);
}

// The face material has 96 m wrap, orthogonal to the survey's dip and
// strike. Each sample stores the bent normal, pigment and sky integral.
vec4 jointSample(vec2 uv,float lod) {
    vec4 raw=textureLod(geologyBlocks,vec3(uv,1.),lod);
    return vec4((raw.rg*255.-128.)/127.,raw.b*(255./128.),raw.a);
}

struct JointField {
    vec3 slope;
    float pigment;
    float sky;
};

JointField jointField(vec3 position,vec3 axis,vec3 lod,vec3 macro) {
    vec3 q=position*(1./96.);
    lod+=log2(177./96.)-.56;
    vec3 w=axis*axis;
    w=max(w*w-.019,vec3(0.));
    w*=w;
    w/=dot(w,vec3(1.));
    vec4 x=vec4(0.),y=vec4(0.),z=vec4(0.);
    if(w.x>0.)x=jointSample(q.yz,lod.x)*w.x;
    if(w.y>0.)y=jointSample(q.xz+vec2(.73,.41),lod.y)*w.y;
    if(w.z>0.)z=jointSample(q.xy,lod.z)*w.z;
    vec2 state=x.ba+y.ba+z.ba;
    vec3 bent=geologyFrame*(vec3(0.,x.rg)+vec3(y.r,0.,y.g)+vec3(z.rg,0.));
    bent-=macro*dot(macro,bent);
    float invRise=inversesqrt(max(.06,1.-dot(bent,bent)));
    return JointField(bent*invRise,state.x,clamp(state.y,0.,1.));
}

// A clipped cosine about the opening. Its integral over the sphere
// divided by pi is precisely the stored access. Many unresolved facets
// soften the cutoff. The limiting lobe preserves the total energy.
float jointBeam(float c,float sky,float aperture) {
    float cut=(1.-sky)*aperture;
    return clamp(sky*(c-cut)/max(.0001,c*(1.-cut)*(1.-cut)),0.,1.);
}
#endif
