#version 460
#extension GL_GOOGLE_include_directive : require
#include "branches.glsl"
#include "bough_atlas_axes.glsl"
layout(std430,binding=0) readonly buffer Mesh { uvec4 vertices[]; };
layout(location=0) out vec3 details;
layout(location=1) out vec4 gradient;
layout(location=2) out vec2 location;
void main(){
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    vec3 q=vec3(v.point.xy,v.point.z*2.-1.);
    uint i=uint(gl_InstanceIndex);
    ivec2 cell=ivec2(i&7u,i>>3);
    vec3 p=q*boughCellAxes(cell);
    location=p.xy;
    vec2 center=vec2(cell)+.5+p.xy*boughScale;
    gl_Position=vec4(center*(2.*boughGridInv)-1.,.5+p.z/boughDepthSpan,1.);
    bool wood=v.tint<0.;
    details=vec3(v.uv,v.tint);
    gradient=vec4(wood?v.normal:v.slope*v.normal,v.sky);
    // Stem normals are almost horizontal. Keep their unnormalised
    // projected area in xy and the axial visibility coefficient in z.
    if(v.tint<-.5)gradient.xyz=vec3(.5*v.normal.xy,.75*v.slope);
}
