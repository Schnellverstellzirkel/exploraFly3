#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"
#include "pages.glsl"
#include "mist.glsl"
#include "stone.glsl"
#include "geology_specular.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"
layout(binding=3) uniform sampler3D scatter;
layout(binding=4) uniform sampler3D through;
layout(push_constant) uniform Shore {PageEye eye; vec4 limits;};
layout(location=0) in vec3 point;
layout(location=1) in vec4 local;
layout(location=2) in vec3 radial;
layout(location=3) flat in vec4 light;
layout(location=4) flat in vec4 phase;
layout(location=0) out vec4 result;

void main() {
    float d=length(point);
    float pixel=d*2.*lens.up.w*limits.w;
    vec3 face=cross(dFdy(local.xyz),dFdx(local.xyz));
    vec3 geo=face*inversesqrt(max(1.e-25,dot(face,face)));
    vec3 n=normalize(geo+(.18+phase.w/max(.28,1.-phase.w))*radial);
    float footprint=pixel*inversesqrt(max(.18,dot(n,-point/max(.01,d))));
    Rock mineral=sampleRock(local.xyz+phase.xyz*4.8,n,4.8,footprint,false);
    vec3 grad=mineral.slope*.91;
    float fine=1.-smoothstep(.004,.023,footprint);
    if(fine>0.) {
        Rock grain=sampleRock(local.xyz+phase.zxy,n,.68,footprint,false);
        grad+=grain.slope*(fine*.57);
        mineral.ratio*=mix(1.,.43+.57*grain.ratio,fine);
    }
    n=normalize(n+grad-n*dot(n,grad));
    vec3 gneiss=mix(vec3(.099,.102,.101),vec3(.211,.194,.159),phase.z);
    vec3 stoneColor=gneiss*clamp(mineral.ratio,.27,2.1)*light.z*(1.-.43*light.w);
    float supportHeight=local.w;
    float cavity=.43+.57*smoothstep(-.03,.22,supportHeight);
    float skyView=clamp(.5+.5*n.z,0.,1.)*light.x;
    vec3 diffuse=cloudAmbient(point.xy,grid.eye.z+point.z)*
                 (vec3(.155,.14,.12)+vec3(.66,.83,1.08)*skyView);
    vec3 beam=direct.rgb*(light.y*max(0.,dot(n,sun.xyz))*.318309886);
    vec3 sparkle=normalize(n+.69*mineral.slope);
    float specular=geologyShine(n,-point/max(.01,d),sun.xyz,sparkle,footprint,light.w,0.,0.);
    vec3 reflected=stoneColor*(diffuse*cavity+beam)+direct.rgb*(specular*light.y);
    vec2 uv=gl_FragCoord.xy*limits.zw;
    result=vec4(travel(scatter,through,uv,d,reflected),1./gl_FragCoord.w);
}
