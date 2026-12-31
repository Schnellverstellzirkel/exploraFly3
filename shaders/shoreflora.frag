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
#include "shoreflora_air.glsl"
layout(push_constant) uniform Shore {PageEye eye; vec4 limits;};
layout(location=0) in vec3 point;
layout(location=1) in vec4 local;
layout(location=2) in vec3 radial;
layout(location=3) flat in vec4 light;
layout(location=4) flat in vec4 phase;
layout(location=5) flat in vec4 ground;
layout(location=6) flat in vec3 substrate;
layout(location=7) flat in vec2 shore;
layout(binding=9) uniform sampler2D crests;
layout(binding=10) uniform sampler2D strata;
layout(location=0) out vec4 result;

// Ground radiosity reaching this facet. A light-facing point cannot see
// its shadow on the support plane of a convex hull. On the other faces,
// intersect the visible ground hemisphere with a bounded shadow wedge.
// See research/shoreflora/bounce.cpp for the closed polygonal reference.
vec3 incident(vec3 face) {
    float z=max(.0001,local.w*ground.w);
    float mu=clamp(dot(face,ground.xyz),-1.,1.);
    float g=.5-.5*mu;
    float lightCos=max(0.,dot(ground.xyz,sun.xyz));
    float reach=max(0.,-dot(face,sun.xyz))*(.85+.45*mu+1.23*z);
    float a=z*(lightCos+.86)+mu*reach;
    float cosine=a*inversesqrt(max(1.e-10,a*a+reach*reach*(1.-mu*mu)));
    float lit=clamp(.5*(cosine-mu),0.,g);
    float open=g*clamp(.43+.31*mu+.62*z/(z+.16),0.,1.);
    vec3 sky=cloudAmbient(point.xy,grid.eye.z+point.z)*
             (vec3(.155,.14,.12)+vec3(.66,.83,1.08)*light.x);
    vec3 reflected=sky*open+direct.rgb*(light.y*lightCos*lit*.318309886);
    return sky*(1.-g)+substrate*reflected;
}

// Secondary fractures share the two steep regional joint directions.
// Nearest 1/64 horizontal coefficients make the 6 m material wrap
// exactly on the same 384 m chart as the triplanar bedrock. Oblique
// gradients map by the transpose of the world-to-texture transform.
Rock bedding(vec3 surface,vec3 n,float footprint) {
    const vec3 u=vec3(9./64.,63./64.,.052407779);
    const vec3 v=vec3(-60./64.,-23./64.,.140540835);
    const vec3 w=normalize(cross(u,v));
    const mat3 frame=mat3(u,v,vec3(12./64.,-5./64.,w.z));
    const mat3 normals=mat3(normalize(cross(v,frame[2])),normalize(cross(frame[2],u)),w);
    vec3 a=n*normals;
    a*=a;
    a*=a;
    a/=dot(a,vec3(1.));
    vec3 q=(surface*frame)/6.;
    float lod=log2(max(.01,1024.*footprint/6.))+.16;
    vec4 x=textureLod(strata,q.yz,lod);
    vec4 y=textureLod(strata,q.xz+vec2(.73,0.),lod);
    vec4 z=textureLod(strata,q.xy,lod);
    vec3 slope=vec3(0.,x.rg-.5)*a.x+vec3(y.r-.5,0.,y.g-.5)*a.y+vec3(z.rg-.5,0.)*a.z;
    vec2 sampleBA=x.ba*a.x+y.ba*a.y+z.ba*a.z;
    float ratio=sampleBA.x*(255./128.);
    return Rock(2.*(frame*slope),ratio*ratio,sampleBA.y);
}

void main() {
    float d=length(point);
    float pixel=d*2.*lens.up.w*limits.w;
    vec3 face=cross(dFdy(local.xyz),dFdx(local.xyz));
    vec3 geo=face*inversesqrt(max(1.e-25,dot(face,face)));
    vec3 n=normalize(geo+(.18+phase.w/max(.28,1.-phase.w))*radial);
    // Crest depth is distinct from the dry terrain attachment. Use
    // the same reverse-Z test as water so passing waves hide the foot.
    if(shore.y>=0. && grid.eye.z<128. && grid.eye.z+point.z<3. &&
       textureLod(crests,gl_FragCoord.xy*limits.zw,0.).x>gl_FragCoord.z)discard;
    float footprint=pixel*inversesqrt(max(.18,dot(n,-point/max(.01,d))));
    vec3 surface=local.xyz+phase.xyz*4.8;
    if(shore.y>=0.) {
        // Periodic world coordinates preserve material across adjacent
        // slabs and through LOD. 384 m contains both texture periods.
        vec2 anchor=(vec2(eye.index%196608)+.5)*(1./512.)-eye.residual;
        surface=vec3(anchor+point.xy,grid.eye.z+point.z+dropAt(point.xy));
    }
    Rock mineral=sampleRock(surface,n,4.8,footprint,false);
    vec3 grad=mineral.slope*.91;
    float fine=1.-smoothstep(.004,shore.y>=0.?.095:.023,footprint);
    if(fine>0.) {
        Rock grain=shore.y>=0.?sampleRock(surface,n,.64,footprint,false):
                               sampleRock(local.xyz+phase.zxy,n,.68,footprint,false);
        float amount=fine*(shore.y>=0.?.81:.57);
        grad+=grain.slope*amount;
        mineral.ratio*=mix(1.,grain.ratio,amount);
        mineral.relief+=amount*(grain.relief-.57)*.5;
    }
    if(shore.y>=0. && footprint<.34) {
        Rock joints=bedding(surface,n,footprint);
        float resolved=1.-smoothstep(.055,.34,footprint);
        grad+=joints.slope*(.61*resolved);
        mineral.ratio*=mix(1.,joints.ratio,.66*resolved);
        mineral.relief+=resolved*(joints.relief-.5)*.44;
    }
    vec3 diffuse=incident(n);
    n=normalize(n+grad-n*dot(n,grad));
    vec3 gneiss=mix(vec3(.099,.102,.101),vec3(.211,.194,.159),phase.z);
    float wet=light.w;
    if(shore.y>=0.) {
        // The water line crosses the mesh in metres. The lower stain
        // follows the mineral relief while the upper splash edge has a
        // much longer range on the exposed coast than on inland lakes.
        float z=shore.x+local.z;
        float breakUp=(mineral.relief-.57)*mix(.19,.42,shore.y);
        float edge=min(.35,footprint);
        float top=mix(.28,1.44,shore.y)+breakUp;
        wet=1.-smoothstep(.025-edge,max(.1,top)+edge,z);
        float stain=smoothstep(.025-edge,.13+edge,z-breakUp)*
                    (1.-smoothstep(.27-edge,.74+edge,z-breakUp))*shore.y;
        gneiss*=mix(vec3(1.),vec3(.46,.51,.41),stain);
        float iron=smoothstep(.55,.93,mineral.relief)*smoothstep(.49-edge,.8+edge,z)*
                   (1.-smoothstep(1.07-edge,1.68+edge,z))*shore.y;
        gneiss*=mix(vec3(1.),vec3(1.59,1.17,.73),iron);
    }
    vec3 stoneColor=gneiss*clamp(mineral.ratio,.27,2.1)*light.z*(1.-.48*wet);
    vec3 beam=direct.rgb*(light.y*max(0.,dot(n,sun.xyz))*.318309886);
    vec3 sparkle=normalize(n+.69*mineral.slope);
    float specular=geologyShine(n,-point/max(.01,d),sun.xyz,sparkle,footprint,wet,0.,0.);
    vec3 reflected=stoneColor*(diffuse+beam)+direct.rgb*(specular*light.y);
    vec2 uv=gl_FragCoord.xy*limits.zw;
    result=shoreAtmosphere(point,uv,reflected);
}
