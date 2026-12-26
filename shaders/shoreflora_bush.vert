#version 460
#extension GL_GOOGLE_include_directive : require
#define SHORE_BUSH 1
#include "shoreflora.glsl"
#include "branches.glsl"
#include "botanics.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"

layout(location=0) out vec3 point;
layout(location=1) out vec3 radiance;
layout(location=2) out vec3 tex;

float shootSun(vec3 p,vec3 ray,bool tall) {
    // Chord from the visible spray to the outer crown. Correct the
    // statistical self-shadow of the emitting shoot. See bushes.cpp.
    p.z=max(0.,p.z)-(tall?.34:.24);
    float z=clamp(ray.z,0.,1.);
    vec3 scale=vec3(1./.41,1./.41,1./(tall?.32:.22));
    p*=scale;
    p*=inversesqrt(max(1.,dot(p,p)));
    ray*=scale;
    float a=dot(ray,ray),b=dot(ray,p);
    float run=max(0.,(sqrt(max(0.,b*b+a*(1.-dot(p,p))))-b)/a);
    return mix(exp2(-(tall?3.5:4.9)*run),1.,.08+z*(.67-.54*z));
}

void main() {
    Clast plant=clasts[bushAddress(uint(gl_InstanceIndex))];
    uint variant=plant.data.z&15u;
    BranchVertex bud=unpackBranch(twigs[variant*234u+uint(gl_VertexIndex)]);
    mat3 axes=growth(support(plant.data));
    vec3 local=windBend(bud.point,plant.data.z,axes);
    float height=max(0.,bud.point.z);
    point=plant.root.xyz+local*plant.root.w;
    vec3 n=normalize(axes*bud.normal);
    float sky=unpackSnorm4x8(plant.data.x).w;
    float beam=unpackSnorm4x8(plant.data.y).w;
    vec3 diffuse=cloudAmbient(point.xy,grid.eye.z+point.z)*
                 (vec3(.155,.14,.12)+vec3(.66,.83,1.08)*sky);
    float light=shootSun(bud.point,sun.xyz*axes,variant>=8u);
    if(bud.tint<0.) {
        vec3 bark=branchBark(2,height,bud.tint);
        radiance=bark*(diffuse*(bud.sky*(.5+.5*n.z))+
                      direct.rgb*(.318309886*max(0.,dot(n,sun.xyz))*beam*light));
    }else{
        vec3 view=-point*inversesqrt(max(.00001,dot(point,point)));
        Botanical leaves=botanicsBranch(n,view,sun.xyz,2u,bud.sky,light);
        radiance=diffuse*leaves.sky+direct.rgb*(.318309886*beam)*leaves.beam;
    }
    tex=vec3(bud.uv,bud.tint);
    gl_ClipDistance[0]=point.z+grid.eye.z;
    gl_Position=project(lens,point);
}
