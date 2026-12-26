#include "wyvern.glsl"
#include "enamel.glsl"
#include "air.glsl"
#include "sky.glsl"
#include "panorama.glsl"
layout(binding=8) uniform sampler2D surroundings;
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"
#include "caster.glsl"
#include "aircraftlight.glsl"
#include "aircraftlight_sun.glsl"
layout(binding=4) uniform sampler2D aircraftMap;

layout(binding=2) uniform sampler2D sky;
layout(binding=3) uniform sampler2D occlusion;
layout(location=0) in vec3 localPos;
layout(location=1) in vec3 relative;
layout(location=2) in vec3 normal;
layout(location=3) in vec4 details;
layout(location=4) flat in int material;
layout(location=0) out vec4 color;

float pow5(float t){float q=t*t;return t*q*q;}
float visibility(){
    vec2 cell=gridPoint(grid,relative.xy);
    return cloudLight(relative.xy,grid.eye.z+relative.z)*airLight(occlusion,cell,grid.eye.z+relative.z)*aircraftSun(aircraftMap,relative,normalize(normal)*(gl_FrontFacing?1.:-1.));
}
vec3 environment(vec3 reflected,float rough){
    vec3 light=exteriorRadiance(surroundings,reflected,rough);
    return mix(light,ambient.rgb,smoothstep(.35,1.,rough)*.74);
}
// Height-correlated Smith visibility, Schlick Fresnel, GGX NDF.
vec3 specular(vec3 n,vec3 v,vec3 f0,float roughness){
    float nv=max(.0001,dot(n,v)),nl=max(0.,dot(n,sun.xyz));
    vec3 h=normalize(v+sun.xyz);
    float nh=max(0.,dot(n,h)),vh=max(0.,dot(v,h));
    float a=roughness*roughness;
    float a2=a*a;
    float d=nh*nh*(a2-1.)+1.;
    float distribution=a2/(pi*d*d);
    float u=nl*sqrt(a2+(1.-a2)*nv*nv);
    float l=nv*sqrt(a2+(1.-a2)*nl*nl);
    float masking=.5/max(.000001,u+l);
    return mix(f0,vec3(1),pow5(1.-vh))*(distribution*masking);
}
