#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "botanics.glsl"
layout(std430,binding=0) readonly buffer Mesh { uvec4 vertices[]; };
struct Tree { vec4 base; vec4 shape; };
layout(std430,binding=1) readonly buffer Grove { Tree trees[]; };
layout(push_constant) uniform View { vec4 right,up,forward,eye,sun; };
layout(location=0) out vec4 details;
layout(location=1) out vec3 radiance;

void main() {
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    Tree inst=trees[gl_InstanceIndex];
    int species=int(inst.shape.w);
    vec3 p=v.point*vec3(inst.shape.zz,inst.base.w);
    mat2 yaw=mat2(inst.shape.xy,vec2(-inst.shape.y,inst.shape.x));
    p.xy=yaw*p.xy;
    v.normal.xy=yaw*v.normal.xy;
    vec3 delta=p+inst.base.xyz-eye.xyz;
    vec3 V=eye.w>0.?normalize(-delta):-forward.xyz;
    float beam=branchSun(v,branchRay(sun.xyz,uint(species),inst.shape.z,inst.base.w));
    vec3 direct=vec3(1.95,1.90,1.80),ambient=vec3(.375,.445,.55);
    if(v.tint<0.) {
        vec3 albedo=branchBark(species,v.point.z,v.tint);
        float vis=beam*max(0.,dot(sun.xyz,v.normal));
        float sky=v.sky*(.54+.43*v.normal.z);
        radiance=albedo*(direct*vis+ambient*sky);
    }else{
        Botanical b=botanicsBranch(normalize(v.normal),V,sun.xyz,uint(species),v.sky,beam);
        radiance=direct*b.beam+ambient*b.sky;
    }
    details=vec4(v.uv,v.tint,v.sky);
    vec3 projected=vec3(dot(delta,right.xyz),-dot(delta,up.xyz),dot(delta,forward.xyz));
    gl_Position=vec4(projected.x/right.w,projected.y/up.w,.5-projected.z/48.,1.);
    if(eye.w>0.) gl_Position.zw=vec2(.1,projected.z);
}
