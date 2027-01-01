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

// Model a thicket as six local leaf volumes. Optical depth adds along
// the sunlight path. Skip leaves of the emitting shoot up to half of
// the mean radius. The weight folds in the intercepted sky below them.
float thicketBeam(vec3 p,vec3 ray,uint first,uint emitting) {
    float path=0.;
    const float r=.19;
    for(uint i=0u;i<6u;++i) {
        vec3 q=centres[first+i].xyz-p;
        float z=dot(ray,q);
        float span=sqrt(max(0.,r*r-dot(q,q)+z*z));
        float near=i==emitting?.115:.012;
        path+=max(0.,z+span-near)-max(0.,z-span-near);
    }
    return exp2(-4.6*path);
}

void main() {
    Clast plant=clasts[bushAddress(uint(gl_InstanceIndex))];
    uint variant=plant.data.z&15u;
    BranchVertex bud=unpackBranch(twigs[variant*234u+uint(gl_VertexIndex)]);
    mat3 axes=growth(support(plant.data),plant.data);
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
    }else if((plant.data.w&0xff0000u)!=0u){
        // Light reflected from the top and transmitted from the back.
        float mass=unpackUnorm4x8(plant.data.w).z;
        vec3 leaf=mix(vec3(.112,.107,.041),vec3(.103,.163,.043),mass);
        vec3 up=normalize(n+vec3(0.,0.,.42)+axes[2]*.74);
        float incidence=dot(up,sun.xyz);
        float access=.22+.78*bud.sky;
        vec3 scatter=max(0.,incidence)*leaf+max(0.,-incidence)*leaf*vec3(.41,.57,.17);
        float open=thicketBeam(bud.point,sun.xyz*axes,variant*6u,uint(gl_VertexIndex)/39u);
        radiance=(leaf*diffuse*access+
                  scatter*direct.rgb*(.318309886*(.07+.93*open)*beam))*(.94+.54*mass);
    }else{
        vec3 view=-point*inversesqrt(max(.00001,dot(point,point)));
        Botanical leaves=botanicsBranch(n,view,sun.xyz,2u,bud.sky,light);
        radiance=diffuse*leaves.sky+direct.rgb*(.318309886*beam)*leaves.beam;
    }
    tex=vec3(bud.uv,bud.tint);
    gl_ClipDistance[0]=point.z+grid.eye.z;
    gl_Position=project(lens,point);
}
