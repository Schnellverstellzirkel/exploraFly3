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

layout(location=5) out vec3 bladeNormal;
layout(location=6) out float coating;
#include "shoreflora_thicket.glsl"

void main() {
    uint lane=uint(gl_InstanceIndex);
    uint key=shootBatches[lane>>2u];
    Clast plant=clasts[key>>5u];
    uint rank=(key&31u)+(lane&3u);
    if(rank>=(plant.data.w&255u)) {
        gl_Position=vec4(0.,0.,-1.,1.);
        gl_ClipDistance[0]=-1.;
        return;
    }
    uint j=shootNumber(rank,plant.data.z);
    uint stem=j/5u;
    uint variant=shrubVariant(plant.data);
    uint first=variant*234u+39u*stem+9u+6u*(j%5u);
    uvec4 src=twigs[24u*234u+uint(gl_VertexIndex)];
    vec3 mm=vec3(unpackSnorm2x16(src.x),unpackSnorm2x16(src.y).x)*vec3(128.,256.,128.);
    vec4 leaf=unpackSnorm4x8(src.z);
    tex=vec3(unpackSnorm2x16(src.w)*2.,leaf.w);

    BranchVertex a=unpackBranch(twigs[first+2u]);
    BranchVertex b=unpackBranch(twigs[first+3u]);
    float flip=unpackUnorm2x16(twigs[first].w).x<.875?1.:-1.;
    bool left=mm.x*flip<0.;
    uint wing=first+(left?0u:4u);
    vec3 nearEdge=unpackBranch(twigs[wing]).point-a.point;
    vec3 farEdge=unpackBranch(twigs[wing+1u]).point-b.point;
    // Unfold about the rib common to both halves. Exact interpolation
    // on either side of the projected diagonal keeps the nodes attached.
    float v=mm.y/250.,u=abs(mm.x)/120.;
    float twist=left?min(u,v):max(0.,u+v-1.);
    vec3 dx=mix(nearEdge,farEdge,v)*(left?-flip:flip);
    vec3 along=b.point-a.point;
    vec3 p=a.point+v*along+nearEdge*u+(farEdge-nearEdge)*twist;
    vec3 z=normalize(cross(dx,along));
    if(z.z<0.)z=-z;
    float depth=length(dx)/120.;
    p+=z*(mm.z*depth);

    mat3 axes=growth(support(plant.data),plant.data);
    point=plant.root.xyz+windBend(p,plant.data.z,axes)*plant.root.w;
    float sky=unpackSnorm4x8(plant.data.x).w;
    float beam=unpackSnorm4x8(plant.data.y).w;
    vec3 diffuse=cloudAmbient(point.xy,grid.eye.z+point.z)*
                 (vec3(.155,.14,.12)+vec3(.66,.83,1.08)*sky);
    float open=thicketBeam(p,sun.xyz*axes,variant*6u,stem);
    sunray=vec4(sun.xyz,(.022+.978*open)*beam*.318309886);
    viewer=vec4(normalize(-point),unpackUnorm4x8(plant.data.w).z);
    bladeNormal=axes*mat3(normalize(dx),normalize(along),z)*leaf.xyz;
    radiance=diffuse*(.14+.86*mix(a.sky,b.sky,v));
    coating=mix(a.tint,b.tint,v);
    gl_ClipDistance[0]=point.z+grid.eye.z;
    gl_Position=project(lens,point);
}
