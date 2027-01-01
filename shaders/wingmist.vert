#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"

struct Volume { vec4 centre, x, y, z; };
layout(std430,binding=1) readonly buffer Parcels { Volume volumes[]; };
layout(binding=3) uniform sampler2D horizonMap;
layout(binding=7) uniform sampler2D surround;
layout(location=0) out vec3 relative;
layout(location=1) flat out vec4 origin;
layout(location=2) flat out mat3 inverseShape;
layout(location=5) flat out vec4 skylight;
layout(location=6) flat out vec3 ground;

void main(){
    Volume v=volumes[gl_InstanceIndex];
    // Outward winding. Rasterize the exit faces only, so inside views
    // and ellipsoids straddling the eye plane still get a single ray.
    const vec2 quad[6]=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                             vec2(-1,-1),vec2(1,1),vec2(-1,1));
    int axis=gl_VertexIndex/12;
    float signZ=gl_VertexIndex%12<6?1.:-1.;
    vec2 uv=quad[gl_VertexIndex%6];
    vec3 b=vec3(uv.x,signZ*uv.y,signZ);
    b=axis==0?b.zxy:axis==1?b.yzx:b;
    vec3 p=v.centre.xyz;
    mat3 shape=mat3(v.x.xyz,v.y.xyz,v.z.xyz);
    relative=p+shape*b;
    gl_Position=project(lens,relative);
    inverseShape=transpose(mat3(v.x.xyz/dot(v.x.xyz,v.x.xyz),
                                v.y.xyz/dot(v.y.xyz,v.y.xyz),
                                v.z.xyz/dot(v.z.xyz,v.z.xyz)));
    origin=vec4(inverseShape*(-p),v.centre.w);

    // Probe broad illumination once per primitive. The opaque airframe
    // shadow is resolved along the visible column in the fragment stage.
    float altitude=grid.eye.z+p.z;
    float beam=cloudLight(p.xy,altitude);
    if(beam>0.)beam*=airLight(horizonMap,gridPoint(grid,p.xy),altitude);
    skylight=vec4(cloudAmbient(p.xy,altitude),beam);
    ground=.5*(textureLod(surround,vec2(.694,.57),3.).rgb
              +textureLod(surround,vec2(.806,.43),3.).rgb);
}
