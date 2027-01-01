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
layout(location=7) flat out vec4 flow;

void main(){
    Volume v=volumes[gl_InstanceIndex];
    // Outward winding. Rasterize the exit faces only, so inside views
    // and ellipsoids straddling the eye plane still get a single ray.
    vec3 b=2.*vec3((ivec3(gl_VertexIndex)>>ivec3(0,1,2))&1)-1.;
    vec3 p=v.centre.xyz;
    vec3 stretch=vec3(v.x.w,v.y.w,v.z.w);
    float amount=length(stretch);
    flow=vec4(stretch/max(amount,.0001),amount);
    // Bound the deformed pressure lobes. Tip cores retain exact support.
    float dilation=amount>0.?1.18:1.;
    mat3 shape=mat3(v.x.xyz,v.y.xyz,v.z.xyz);
    relative=p+shape*(b*dilation);
    gl_Position=project(lens,relative);
    inverseShape=transpose(mat3(v.x.xyz/dot(v.x.xyz,v.x.xyz),
                                v.y.xyz/dot(v.y.xyz,v.y.xyz),
                                v.z.xyz/dot(v.z.xyz,v.z.xyz)))/dilation;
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
