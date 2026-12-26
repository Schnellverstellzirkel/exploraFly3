#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "botanics.glsl"

// Orthographic radiometry test. Optional paired-view reference independently
// measures the probability that a visible point has a clear path to the sun.
layout(std430,binding=0) readonly buffer Mesh {uvec4 vertices[];};
layout(push_constant) uniform Lab {vec4 right,up,V,sr,su,L;};
layout(location=0) out vec3 tint;
#if BOTANICS_RAY >= 2
layout(location=1) out vec3 shadow;
layout(location=2) out vec4 signal;
layout(location=3) out vec3 estimated;
#if BOTANICS_RAY == 3
layout(location=4) out vec3 sky;
layout(location=5) out vec3 baked;
#endif
#elif BOTANICS_RAY == 0
layout(location=1) out vec3 beam;
layout(location=2) out vec3 sky;
layout(location=3) flat out vec2 stand;
#endif
const vec3 Y=vec3(.2126,.7152,.0722);
vec3 ortho(vec3 p,vec4 x,vec4 y,vec4 z){
    return vec3(dot(x.xyz,p)/x.w,dot(y.xyz,p)/y.w,.5+dot(z.xyz,p)/30.);
}

void main(){
    uint id=uint(gl_InstanceIndex);
    uint sp=id/4u;
    float reference=sp==0u?2.35:sp==1u?2.45:2.8;
    float radius=L.w>0.?2.03:reference;
    float height=L.w>0.?7.33:16.;
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec3 n=normalize(v.normal);
    vec3 p=v.point*vec3(radius,radius,height)-vec3(0.,0.,.5*height);
    tint=vec3(v.uv,v.tint);
#if BOTANICS_RAY == 1
    gl_Position=vec4(ortho(p,sr,su,L),1.);
#else
    gl_Position=vec4(ortho(p,right,up,V),1.);
    float visibility=branchSun(v,branchRay(L.xyz,sp,radius,height));
#if BOTANICS_RAY >= 2
    vec3 q=ortho(p,sr,su,L);
    shadow=vec3((vec2(id%4u,sp)+.5+.5*q.xy)/vec2(4.,3.),q.z);
    Botanical b=botanicsCrown(n,V.xyz,L.xyz,sp,v.sky,1.);
    signal=vec4(b.beam,visibility);
#if BOTANICS_RAY == 3
    Botanical branch=botanicsBranch(n,V.xyz,L.xyz,sp,v.sky,visibility,v.slope);
    estimated=branch.beam;
    sky=branch.sky;
    baked=b.sky;
    if(L.w>0.){
        // Integrate the stretched ray's axial cubic over the world sky.
        float z=16.*radius/(16.*radius+reference*height);
        float mean=v.sky+v.normal.z*v.slope*(z*z-.25);
        Botanical stretched=botanicsBranch(n,V.xyz,L.xyz,sp,mean,visibility,v.slope);
        baked=branch.sky;
        sky=stretched.sky;
    }
    // Both sky estimates are independent of L. Store the uniform-access
    // response on the first light sample, the baseline on the others.
    if(V.w>0.) baked=botanicsBranch(n,V.xyz,L.xyz,sp,v.sky,visibility).sky;
#else
    estimated=b.beam*visibility;
#endif
#else
    if(v.tint<0.){
        vec3 bark=branchBark(int(sp),v.point.z,v.tint);
        beam=bark*(visibility*max(0.,dot(n,L.xyz)));
        sky=bark*(v.sky*(.5+.5*n.z));
    }else{
        Botanical b=botanicsBranch(n,V.xyz,L.xyz,sp,v.sky,visibility,v.slope);
        beam=b.beam;
        sky=b.sky;
    }
    vec2 mixPB=vec2(equal(uvec2(sp),uvec2(1u,2u)));
    Botanical f=botanicsForest(vec3(0.,0.,1.),V.xyz,L.xyz,mixPB);
    stand=vec2(dot(f.beam,Y),dot(f.sky,Y));
#endif
#endif
}
