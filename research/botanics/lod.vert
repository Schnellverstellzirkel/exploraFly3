#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "botanics.glsl"

// Orthographic radiometry test. Every instance uses the actual production
// geometry and map. No exposure or post-processing.
layout(std430,binding=0) readonly buffer Mesh {uvec4 vertices[];};
layout(push_constant) uniform Lab {vec4 right,up,V,L;};
layout(location=0) out vec3 tint;
layout(location=1) out vec3 beam;
layout(location=2) out vec3 sky;
layout(location=3) flat out vec2 stand;
const vec3 Y=vec3(.2126,.7152,.0722);

void main(){
    uint sp=uint(gl_InstanceIndex);
    float radius=sp==0u?2.35:sp==1u?2.45:2.8;
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec3 n=normalize(v.normal);
    vec3 p=v.point*vec3(radius,radius,16.)-vec3(0.,0.,8.);
    float visibility=branchSun(v,branchRay(L.xyz,sp,radius,16.));
    if(v.tint<0.){
        vec3 bark=branchBark(int(sp),v.point.z,v.tint);
        beam=bark*(visibility*max(0.,dot(n,L.xyz)));
        sky=bark*(v.sky*(.5+.5*n.z));
    }else{
        Botanical b=botanicsBranch(n,V.xyz,L.xyz,sp,v.sky,visibility);
        beam=b.beam;
        sky=b.sky;
    }
    vec2 mixPB=vec2(equal(uvec2(sp),uvec2(1u,2u)));
    Botanical f=botanicsForest(vec3(0.,0.,1.),V.xyz,L.xyz,mixPB);
    stand=vec2(dot(f.beam,Y),dot(f.sky,Y));
    tint=vec3(v.uv,v.tint);
    gl_Position=vec4(dot(right.xyz,p)/right.w,dot(up.xyz,p)/up.w,
                     .5+dot(V.xyz,p)/30.,1.);
}
