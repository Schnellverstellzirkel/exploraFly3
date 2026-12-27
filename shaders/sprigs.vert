#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "sprigs.glsl"

layout(binding=8,std430) readonly buffer Tips {uvec4 tips[];};
layout(location=0) out vec3 worldNormal;
layout(location=1) out vec3 toEye;
layout(location=2) out vec4 details;
layout(location=3) flat out vec4 visibility;
layout(location=4) flat out uint kind;
layout(location=5) flat out uvec3 boundary;

void main(){
    uvec4 v=tips[gl_VertexIndex];
    uint id=v.w>>24;
    Shoot s=terminal.shoots[id*tipCap+gl_InstanceIndex];
    vec4 p=vec4(unpackSnorm2x16(v.x),unpackSnorm2x16(v.y));
    vec4 n=unpackSnorm4x8(v.z);
    vec4 value=unpackSnorm4x8(v.w);
    vec3 local=p.xyz*vec3(1./1.6,1./.97,.5);
    mat3 m=mat3(s.x.xyz,s.y.xyz,s.z.xyz);
    // At birth the shoot lies exactly on the plane used to build its
    // coverage map. Restore its third dimension as features resolve.
    local.z*=s.o.w;
    vec4 hinge=unpackSnorm4x8(s.parent.w);
    // A two-triangle parent folds across its diagonal. The longer
    // four-triangle strip folds at its middle row instead.
    float crease=hinge.w>0.? 2.*abs(local.y-.5+.5*local.x/hinge.w)-1.
                          : 1.-2.*abs(local.y-.5);
    vec3 point=s.o.xyz+m*local+(crease/6.)*hinge.xyz;
    // The local shape is specified in millimetres. Carry its exact
    // normal through non-uniform crown scaling by the cofactor matrix.
    worldNormal=normalize(mat3(cross(m[1],m[2]),cross(m[2],m[0]),cross(m[0],m[1]))*
                        (n.xyz*vec3(1.,.6,1.)));
    gl_Position=project(lens,point);
    toEye=-point;
    details=vec4(p.w,value.x,n.w*(1./.59),value.y);
    visibility=vec4(s.o.w,s.x.w,s.y.w,s.z.w);
    kind=id/2u;
    boundary=s.parent.xyz;
}
