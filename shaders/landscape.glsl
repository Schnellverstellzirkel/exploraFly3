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
#ifdef MIRRORED
#define GRADE_BINDING 30
#include "erosion.glsl"
#else
#include "caster.glsl"
#include "grove.glsl"
#include "erosion_cache.glsl"
layout(binding=29) uniform sampler2DArray erosionAtlas;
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

#ifdef GRADE_BINDING
#include "subfacet.glsl"
#endif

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
#include "villages_apron.glsl"
#include "lanes_surface.glsl"
#include "geology.glsl"
#include "regions.glsl"

vec3 landscape(vec3 point,float h,float rawFootprint) {
    vec2 cell=gridPoint(grid,point.xy);
    vec4 shape=textureLod(climate,gridUv(grid,cell),0.);
    vec3 broad=terrainNormal(shape.rg);
    int region=regionAt(cell);
    vec4 host=vec4(broad,0.);
#ifdef GRADE_BINDING
    if(region<=OLDEN)host=subfacet(cell,broad,rawFootprint);
#endif
    vec3 macro=host.xyz;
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
        vec4 farm=farmReflectance(region,p.xy,footprint,cosine);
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
        float apron=villageApron(region,p.xy,macro,footprint,g.snow,g.albedo,g.normal);
        float route=laneSurface(region,p.xy,point,macro,rawFootprint,g.snow,g.albedo,g.normal);
        route+=apron*(1.-route);
        response=mix(response,vec2(1.),route);
        stand*=1.-route;
#ifndef MIRRORED
        // At close range the crowns have already been resolved as geometry.
        // Leave the actual forest floor visible between their stems.
        float local=groveWeight(point);
        response.y*=1.-.52*cover*local;
        stand*=1.-local;
#endif
        g.specular*=1.-route;
    }else{
        g=regionalGeology(region,p,macro,shape,view,footprint,response);
    }
#ifndef MIRRORED
    // The ring cache also carries the surveyed displacement at short
    // range. Transport only the remaining procedural part of the slope.
    if(dot(point,point)<320.*320. && host.w<1.) {
        float pitch2=erosionPitch2(macro,view,lens.forward.xyz,rawFootprint);
        vec3 ledge=erosionCached(erosionAtlas,grid,point,shape.rg,broad,g.normal,pitch2);
        g.normal=normalize(mix(ledge,g.normal,host.w));
    }
#endif
    vec3 diffuse=cloudAmbient(point.xy,h)*(vec3(.155,.14,.12)+vec3(.66,.83,1.08)*shape.b);
#ifdef MIRRORED
    float lit=cloudLight(point.xy,h)*groundLight(occlusion,cell);
#else
    float axial=max(.1,-dot(view,lens.forward.xyz));
    float lit=cloudLight(point.xy,h)
        *receiverLight(occlusion,cell,macro,view,rawFootprint*axial*sqrt(axial));
    lit*=planeShade(aircraftMap,point,macro);
    lit*=groveSun(point,groveWeight(point));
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
