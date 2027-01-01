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
layout(location=3) out vec4 sunray;
layout(location=4) out vec4 viewer;

float shootSun(vec3 p,vec3 ray,bool tall) {
    // Chord from the visible spray to the outer crown. Correct the
    // statistical self-shadow of the emitting shoot. See research/shoreflora/bushes.cpp.
    p.z=max(0.,p.z)-(tall?.34:.24);
    float z=clamp(ray.z,0.,1.);
    vec3 scale=vec3(1./.41,1./.41,1./(tall?.32:.22));
    p*=scale;
    p*=inversesqrt(max(1.,dot(p,p)));
    ray*=scale;
    float a=dot(ray,ray),b=dot(ray,p);
    float run=max(0.,(sqrt(max(0.,b*b+a*(1.-dot(p,p))))-b)/a);
    float gap=tall?.04+z*(.68-.51*z):.11+z*(.72-.61*z);
    return mix(exp2(-(tall?3.:4.3)*run),1.,gap);
}

// Match crownShadow along the incident sunlight path. Start beyond
// the emitting leaf cluster to exclude its own statistical opacity.
float thicketBeam(vec3 p,vec3 ray,uint first,uint emitting) {
    float z=abs(ray.z);
    const vec3 scale=heathRadii.x/heathRadii;
    ray*=scale;
    float inv=inversesqrt(dot(ray,ray));
    ray*=inv;
    float path=0.;
    for(uint i=0u;i<6u;++i) {
        vec3 q=(centres[first+i].xyz-p)*scale;
        float b=dot(ray,q);
        float span=sqrt(max(0.,heathRadii.x*heathRadii.x-dot(q,q)+b*b));
        if(i==emitting)b-=.124*z;
        path+=max(0.,b+span)-max(0.,b-span);
    }
    return exp2(-heathDensity(z)*path*inv);
}

void main() {
    Clast plant=clasts[bushAddress(uint(gl_InstanceIndex))];
    uint variant=shrubVariant(plant.data);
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
    sunray=vec4(0.);
    viewer=vec4(0.);
    float light=shootSun(bud.point,sun.xyz*axes,(variant&8u)!=0u);
    if(bud.tint<0.) {
        vec3 bark=branchBark(2,height,bud.tint);
        radiance=bark*(diffuse*(bud.sky*(.5+.5*n.z))+
                      direct.rgb*(.318309886*max(0.,dot(n,sun.xyz))*beam*light));
    }else if((plant.data.w&0xff0000u)!=0u){
        // Project both the source and viewer into the local leaf basis.
        vec3 z=normalize(bud.normal+vec3(0.,0.,1.16));
        vec3 tx=vec3(1.,0.,0.)-z.x/(1.+z.z)*(z+vec3(0.,0.,1.));
        float roll=(bud.slope*(1./1.5)-.5)*6.28318530718;
        vec3 x=tx*cos(roll)+cross(z,tx)*sin(roll);
        mat3 leaf=axes*mat3(x,cross(z,x),z);
        float open=thicketBeam(bud.point,sun.xyz*axes,variant*6u,uint(gl_VertexIndex)/39u);
        sunray=vec4(sun.xyz*leaf,(.022+.978*open)*beam*.318309886);
        viewer=vec4(normalize(-point)*leaf,unpackUnorm4x8(plant.data.w).z);
        radiance=diffuse*(.14+.86*bud.sky);
    }else{
        vec3 view=-point*inversesqrt(max(.00001,dot(point,point)));
        Botanical leaves=botanicsBranch(n,view,sun.xyz,2u,bud.sky,light);
        radiance=diffuse*leaves.sky+direct.rgb*(.318309886*beam)*leaves.beam;
    }
    tex=vec3(bud.uv,bud.tint);
    gl_ClipDistance[0]=point.z+grid.eye.z;
    gl_Position=project(lens,point);
}
