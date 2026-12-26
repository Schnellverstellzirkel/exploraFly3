#include "scene.glsl"
#include "air.glsl"
#include "sky.glsl"
#include "shadow.glsl"
#ifdef MIRRORED
#define CLOUD_LIGHT_BINDING 17
#else
#define CLOUD_LIGHT_BINDING 20
#endif
#include "cloudlight.glsl"
#ifndef MIRRORED
#include "caster.glsl"
layout(binding=14) uniform sampler2D aircraftMap;
#endif
#include "mist.glsl"
#include "stone.glsl"
#include "ecology.glsl"
#include "survey.glsl"
layout(local_size_x=8,local_size_y=8) in;
layout(binding=1) uniform sampler2D depthTex;
layout(binding=2) uniform sampler2D sky;
layout(binding=3) uniform sampler2D heights;
layout(binding=4,rgba16f) uniform writeonly image2D result;
layout(binding=5) uniform sampler2D occlusion;
layout(binding=6) uniform sampler2D climate;

vec3 skyAt(vec3 ray) {
#if defined(MIRRORED) && !defined(PANORAMA)
    float limb=asin(horizon(max(.00001,.001*options.z)));
#else
    float limb=direct.w;
#endif
    return skyColor(sky,ray,sun.xyz,limb);
}
vec3 terrainNormal(vec2 enc) {
    vec2 p=(enc*255.-128.)/127.;
    float z=1.-dot(p,p);
    return vec3(p*sqrt(1.+z),z);
}

#include "botanics.glsl"
#include "plots.glsl"
#include "lanes_surface.glsl"
struct Geology {
    vec3 albedo;
    vec3 normal;
    float snow,tundra,specular;
};
#include "regions.glsl"

Geology geology(vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,vec4 survey){
    vec3 bed=vec3(p.xy,.76*p.z+.135*p.x-.087*p.y);
#ifdef MIRRORED
    Rock primary=sampleRock(bed,macro,335.,footprint,false);
#else
    Rock primary=sampleRock(bed,macro,335.,footprint,true);
    if(footprint<2.4){
        Rock small=sampleRock(vec3(p.y,-p.x,p.z)+primary.relief*2.7,macro.yxz,41.,footprint,false);
        float near=1.-smoothstep(.15,2.4,footprint);
        primary.slope+=vec3(-small.slope.y,small.slope.x,small.slope.z)*(.56*near);
        primary.ratio*=mix(1.,.32+.68*small.ratio,near);
    }
#endif
    float exposed=1.-smoothstep(.72,.98,macro.z);
    vec3 grad=primary.slope*(1.38*exposed+.44);
    vec3 n=normalize(macro+grad-macro*dot(macro,grad));
    vec3 rock=vec3(.16,.145,.134);
    float growth=smoothstep(.18,.68,survey.r);
    float snow=smoothstep(.13,.74,survey.g);
    vec3 color=mix(rock,vec3(.065,.074,.035),growth);
    n=normalize(mix(n,macro,snow*.62));
    color=mix(color,vec3(.87,.914,.95),snow);
    color*=mix(1.,clamp(primary.ratio,.27,2.),(.49+.51*exposed)*(1.-.85*snow));
    color*=mix(mix(.48,1.27,smoothstep(.15,.80,shape.a)),.98,snow);
    color*=mix(.48+survey.a,1.,snow);
    return Geology(color,n,snow,growth,0.);
}

vec3 landscape(vec3 point,float h,float rawFootprint) {
    vec2 cell=gridPoint(grid,point.xy);
    vec4 shape=textureLod(climate,gridUv(grid,cell),0.);
    vec3 macro=terrainNormal(shape.rg);
    int region=regionAt(cell);
    vec3 view=-normalize(point);
    vec3 p=vec3(mod(cell,4096.)*grid.eye.w,h);
    float cosine=max(.18,dot(macro,view));
    float footprint=rawFootprint*inversesqrt(cosine);
    vec2 response=vec2(1.);
    Geology g;
    float stand=0.;
    vec2 species=vec2(0.);
    if(region<=OLDEN){
        vec4 survey=landSurvey(cell,region);
        g=geology(p,macro,shape,view,footprint,survey);
        float openLand=1.-g.snow;
        // A stand viewed from the side fills a larger share of the
        // image than the same footprint viewed from above.
        float cover=survey.b;
        stand=openLand*(1.-pow(max(0.,1.-cover),min(2.4,1./cosine)));
        float growth=smoothstep(.31,.88,survey.r);
        float alpine=smoothstep(490.,960.,h);
        species=vec2(.24*(1.-alpine),.35+.65*alpine);
        vec4 farm=farmReflectance(region,p.xy,footprint);
        float meadow=(1.-alpine)*openLand*growth*smoothstep(.48,.88,macro.z);
        if(meadow>0.||farm.w>0.){
            Pasture grass=pasture(p,macro,view,footprint,growth,1.-shape.a);
            float weight=max(meadow,farm.w);
            response=mix(response,vec2(grass.direct,grass.sky),weight);
            vec3 tint=grass.albedo*(.48+survey.a);
            g.albedo=mix(g.albedo,tint,meadow);
            g.albedo=g.albedo*(1.-farm.w)+grass.ratio*farm.rgb;
            g.normal=normalize(mix(g.normal,grass.normal,weight));
            g.specular*=1.-weight;
        }
        // Forestry and mowing cannot occupy the road surface.
        float route=laneSurface(region,p.xy,point,macro,rawFootprint,g.snow,g.albedo,g.normal);
        response=mix(response,vec2(1.),route);
        stand*=1.-route;
        g.specular*=1.-route;
    }else{
        g=regionalGeology(region,p,macro,shape,view,footprint,response);
    }
    vec3 diffuse=cloudAmbient(point.xy,h)*(vec3(.155,.14,.12)+vec3(.66,.83,1.08)*shape.b);
    float lit=cloudLight(point.xy,h)*groundLight(occlusion,cell);
#ifndef MIRRORED
    lit*=planeShade(aircraftMap,point,macro);
#endif
    vec3 beam=direct.rgb*(lit/pi);
    vec3 surface=g.albedo*(diffuse*response.y+beam*max(0.,dot(g.normal,sun.xyz))*response.x)
        +direct.rgb*(lit*g.specular);
    if(stand>0.){
        Botanical crowns=botanicsForest(macro,view,sun.xyz,species);
        surface=mix(surface,crowns.sky*diffuse+beam*crowns.beam,stand);
    }
    return surface;
}
