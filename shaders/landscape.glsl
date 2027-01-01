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
#include "terrain_light.glsl"
#include "ridge_shadow.glsl"
#ifdef MIRRORED
#define GRADE_BINDING 30
#include "erosion.glsl"
#else
#include "caster.glsl"
#include "grove.glsl"
#include "leaf_area.glsl"
#include "plant_sun.glsl"
#include "branch_shadow.glsl"
layout(binding=34) uniform sampler2D closeShade;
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
#include "stand_aperture.glsl"
#include "plots.glsl"
#include "villages_apron.glsl"
#include "meadow.glsl"
#include "lanes_surface.glsl"
#include "geology.glsl"
#include "quarry.glsl"
#ifndef MIRRORED
#include "bedrock.glsl"
#include "litter.glsl"
#endif
#ifndef LAND_FJORD_ONLY
#include "regions.glsl"
#else
#include "grass.glsl"
#endif

// Analytical directional canopy shadow projection from the 10 m forest cover
// survey and elevation field. Matches groveMap's shadow throw, slope response
// and optical attenuation so mid-to-far forests (400 m to the horizon) cast
// seamless directional shadows onto meadows, roads, clearings and slopes.
float canopyHeight(float cover,float elev) {
    float altScale=mix(1.,.42,smoothstep(280.,920.,elev));
    float mature=mix(9.5,21.5,sqrt(cover));
    return mature*altScale*(1.-smoothstep(920.,1010.,elev));
}

float canopySun(vec2 cell,float h,vec3 macro,int region) {
    if(region>OLDEN||h>1005.||sun.z<=.01)return 1.;
    float ndl=dot(macro,sun.xyz);
    if(ndl<=.005)return 1.;
    float sunH=length(sun.xy);
    vec2 sunDir=sunH>1.e-4?sun.xy/sunH:vec2(1.,0.);
    float effSunH=max(sunH,.08);
    float tanSun=sun.z/effSunH;
    // Exact slope-aware shadow throw distance: S_max = H_max * (n.z * L_h) / (n . L).
    float rayRise=ndl/(max(.22,macro.z)*effSunH);
    float maxThrow=clamp(21.5/max(rayRise,.26),4.,62.);
    vec2 tileOrigin=floor(cell*(1./4096.))*4096.;
    vec2 tileLo=tileOrigin+vec2(.5);
    vec2 tileHi=tileOrigin+vec2(4095.5);
    float vegSpan=float(textureSize(vegetation,0).y);
    float vegUpper=float(region)*max(vegSpan-4096.,0.);
    vec2 invVeg=vec2(1./4096.,1./vegSpan);
    vec2 stepCell=(maxThrow/grid.eye.w)*sunDir;
#ifdef MIRRORED
    const int taps=2;
    const float tStep[2]=float[2](.26,.76);
    const float wStep[2]=float[2](.54,.46);
#else
    // 3-point quadrature matches the 10 m vegetation/DTM Nyquist spacing across
    // the full 4..62 m canopy throw while keeping a lean unrolled loop.
    const int taps=3;
    const float tStep[3]=float[3](.17,.50,.84);
    const float wStep[3]=float[3](.34,.37,.29);
#endif
    float optical=0.;
    for(int k=0;k<taps;++k) {
        vec2 c=clamp(cell+tStep[k]*stepCell,tileLo,tileHi);
        vec2 localC=c-tileOrigin;
        vec4 sv=textureLod(vegetation,vec2(localC.x,localC.y+vegUpper)*invVeg,0.);
        if(sv.b<=.005)continue;
        float density=sv.b*smoothstep(.24,.46,sv.r)*(1.-smoothstep(.55,.88,sv.g));
        if(density<=.005)continue;
        float hs=filteredElevation(heights,grid,c);
        if(hs<=.2||hs>=1010.)continue;
        float ch=canopyHeight(sv.b,hs);
        if(ch<=.5)continue;
        float s=tStep[k]*maxThrow;
        float dz=h+s*tanSun-hs;
        float u=dz/ch;
        // Soft crown-top penumbra, gentle base skirt tolerance, and long-throw breakup.
        float profile=(1.-smoothstep(.50,1.06,u))*smoothstep(-.22,.10,u);
        float clumped=mix(density,sqrt(density),.25);
        float breakup=1.-.40*smoothstep(30.,62.,s);
        optical+=wStep[k]*clumped*profile*breakup;
    }
    if(optical<=.001)return 1.;
    float airmass=clamp(.65/max(.25,sun.z),.80,1.85);
    return mix(.10,1.,exp(-4.2*airmass*optical));
}

#ifdef JOINT_DEPTH
#include "joint_facet.glsl"
vec3 landscape(vec3 point,float h,float rawFootprint,RockSample hit) {
#else
vec3 landscape(vec3 point,float h,float rawFootprint) {
#endif
    vec2 cell=gridPoint(grid,point.xy);
    vec4 shape=textureLod(climate,gridUv(grid,cell),0.);
    vec3 broad=terrainNormal(shape.rg);
    int region=regionAt(cell);
    vec4 host=vec4(broad,0.);
    float fracture=0.;
    vec3 plane=broad;
#ifdef JOINT_DEPTH
    if(region<=OLDEN)
        fracture=jointFacet(hit,point,cell,h,rawFootprint,broad,host,plane);
#elif defined(GRADE_BINDING)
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
    float cover=0.;
    vec2 standIndex=vec2(0.);
#ifdef LAND_FJORD_ONLY
    {
#else
    if(region<=OLDEN){
#endif
        vec4 survey=landSurvey(cell,region);
        int yard=-1;
        vec4 pit=vec4(0.);
        float regrowth=0.;
        if(region==OLDEN && footprint<36.)pit=quarrySurvey(p.xy,footprint,yard,regrowth);
        // Opaque grass and gravel replace albedo, normal and direct
        // response. Skip buried rock unless the snow solver needs it.
        float growth=smoothstep(.31,.88,survey.r);
        float soil=max(regrowth,grassSoil(h,macro.z,survey));
        float grassTier=standingGrass(macro.z,h);
        if(survey.g==0. && (pit.a>=1. || soil>=1. || (grassTier>=1. && survey.r>=.84)))
            g=Geology(vec3(0.),macro,0.,1.,0.);
        else g=geology(p,macro,shape,view,footprint,survey,cell,point.xy,response);
        float sward=max(soil,grassTier*g.tundra);
        float openLand=1.-g.snow;
#ifndef MIRRORED
        float exposed=openLand*(1.-g.tundra)*(1.-sward)*(1.-survey.b);
        if(exposed>0. && macro.z>.57 && footprint<4.){
            vec4 drift;
            vec3 warp=geologyDeform(geologyLayers,p*geologyFrame,drift);
            vec2 joints=bedrock(p,macro,warp,footprint,exposed,g.normal);
            response*=joints;
            g.specular*=joints.x;
        }
#endif
        // A stand viewed from the side fills a larger share of the
        // image than the same footprint viewed from above.
        // Canopy is measured from above. Its projected footprint spans
        // unsupported walls even where the crown generator finds no roots.
        // Test both the coarse rooting cell and the visible shelf beneath it.
        float roots=smoothstep(.35,.62,broad.z);
        cover=survey.b*roots*smoothstep(.15,.55,macro.z);
        stand=openLand*(1.-pow(max(0.,1.-cover),min(2.4,1./cosine)));
        standIndex=survey.ra*15.;
        vec4 farm=(region==OLDEN&&footprint<48.)?farmReflectance(region,p.xy,footprint,cosine):vec4(0.);
        bool arable=h<680. && macro.z>.78 && openLand>.01 && cover<.55;
        float usable=0.;
        if(arable && footprint<36. && farm.a<.999){
            usable=(1.-smoothstep(.07,.55,cover))*openLand*
                   smoothstep(.78,.97,macro.z)*(1.-smoothstep(520.,680.,h));
            if(region==OLDEN){
                vec4 mapped=mappedMeadow(p.xy,footprint,cosine,view);
                farm+=mapped*((1.-farm.a)*usable*smoothstep(.10,.82,h));
            }
        }
        // Keep access to the apron at close range. Larger footprints
        // need the holding list only where measured coverage is missing.
        vec2 local=vec2(0.);
        uint address=0u;
        if(footprint<5.5 || (footprint<19. && usable>0. && farm.a<.999)){
            address=villageAddress(region,p.xy,local);
            if((address>>31u)!=0u && usable>0. && farm.a<.999)
                farm+=fieldResponse(address,local,footprint,growth)*((1.-farm.a)*usable);
        }
        float meadow=sward*openLand;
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
#ifndef MIRRORED
        if(forestBed.w!=0. && dot(point,point)<1225.)
            forestMaterial(point,p.xy,macro,footprint,1.-shape.a,g,response);
        if(forestBed.w!=0. && dot(point,point)<132.25) {
            float density=textureLod(closeShade,.5+.5*groundNdc(point.xy),0.).r;
            response.y*=exp2(-2.88539*density*(1.-smoothstep(8.,11.5,length(point))));
        }
#endif
        if(pit.a>.001)quarrySurface(pit,yard,p,macro,footprint,g,response,stand);
        // Forestry and mowing cannot occupy the road surface.
        float apron=villageApron(address,local,p.xy,macro,footprint,g.snow,g.albedo,g.normal);
        float route=laneSurface(region,p.xy,point,macro,rawFootprint,g.snow,g.albedo,g.normal);
        route+=apron*(1.-route);
        response=mix(response,vec2(1.),route);
        stand*=1.-route;
        // Canopy sky occlusion darkens the ground floor under trees consistently
        // at all distances without affecting the separate botanicsForest sky term.
        response.y*=1.-.52*cover*(1.-.7*route);
#ifndef MIRRORED
        // At near/mid range resolved crowns already stand above the terrain.
        // Leave the shadowed forest floor visible between stems.
        stand*=1.-groveWeight(point);
#endif
        g.specular*=1.-route;
#ifndef LAND_FJORD_ONLY
    }else{
        g=regionalGeology(region,p,macro,shape,view,footprint,cell,response);
    }
#else
    }
#endif
#ifndef MIRRORED
    // The ring cache also carries the surveyed displacement at short
    // range. Transport only the remaining procedural part of the slope.
    if(dot(point,point)<320.*320. && host.w<1.) {
        float pitch2=erosionPitch2(macro,view,lens.forward.xyz,rawFootprint);
        vec3 ledge=erosionCached(erosionAtlas,grid,point,shape.rg,broad,g.normal,pitch2);
        g.normal=normalize(mix(ledge,g.normal,host.w));
    }
#endif
    float cloud=cloudLight(point.xy,h);
#ifdef MIRRORED
    float litBase=cloud*groundLight(occlusion,cell);
    float treeSun=litBase>.005&&(stand<1.||cover<.85)?canopySun(cell,h,macro,region):1.;
#else
    float axial=max(.1,-dot(view,lens.forward.xyz));
    float litBase=cloud
        *receiverLight(occlusion,cell,macro,view,rawFootprint*axial*sqrt(axial));
    if(litBase>0.)litBase*=planeShade(aircraftMap,point,macro)*smallSun(point);
    float treeSun=1.;
    if(region<=OLDEN&&h<1005.&&litBase>.005&&(stand<1.||cover<.85)){
        float groveCov=0.;
        float gSun=groveCentre.w>0.?groveSun(point,macro,groveCov):1.;
        if(groveCov>=.999){
            treeSun=gSun;
        }else{
            float cSun=canopySun(cell,h,macro,region);
            treeSun=mix(cSun,gSun,groveCov);
        }
        treeSun=branchGround(point,treeSun);
    }
#endif
    float clearSky;
    vec3 dome=cloudAmbient(point.xy,h,clearSky);
    vec3 diffuse=slopeFlux(g.normal,broad,shape.b,dome,clearSky,cloud,max(g.tundra,cover),g.snow);
    if(litBase>.001&&region<=OLDEN)
        litBase*=ledgeLight(vec3(point.xy,h-grid.eye.z),plane,host.w,rawFootprint);
    float litGround=litBase*treeSun*tangentVisibility(macro,g.normal,sun.xyz);
    vec3 beam=direct.rgb*(litGround/pi);
    vec3 surface=g.albedo*(diffuse*response.y+beam*max(0.,dot(g.normal,sun.xyz))*response.x)
        +direct.rgb*(litGround*g.specular);
    if(stand>0.){
        // Area-weighted pine and broadleaf fractions in the two SR16 tiles.
        // The darker low-elevation cells in Olden contain more spruce.
        float alpine=smoothstep(280.,640.,h);
        float bright=smoothstep(2.5,4.6,standIndex.y);
        vec2 closed=region==OLDEN?mix(vec2(.16,.35),vec2(.145,.78),bright)
                                  :mix(vec2(.13,.60),vec2(.12,.80),bright);
        vec2 openMix=mix(vec2(.22,.67),vec2(.18,.73),alpine);
        vec2 species=mix(openMix,mix(closed,vec2(.09,.84),alpine),smoothstep(.15,.77,cover));
        // Stand observations already include sub-canopy shade and scattering.
        float litCanopy=litBase*mix(treeSun,1.,smoothstep(.15,.85,cover));
        vec3 canopyBeam=direct.rgb*(litCanopy/pi);
        Botanical crowns=botanicsForest(macro,view,sun.xyz,species);
        vec3 standFlux=slopeFlux(macro,broad,shape.b,dome,clearSky,cloud,cover,g.snow);
        // The stand and the resolved stems share their survey residual.
        float excess=.177*(standIndex.x-13.)+.059*(standIndex.y-4.)-.006*(15.*cover-12.)-.016;
        vec3 pigment=1.+clamp(excess*cover,-.125,.25)*vec3(-.72,.24,-.58);
        float relative=clamp(.4*standIndex.y*standIndex.y/(225.*.03),.36,1.88);
        pigment*=clamp(1.+.64*cover*(relative-1.),.625,1.5625);
        canopyRelief(p,view,sun.xyz,rawFootprint,broad,length(point),
                     cover,species,crowns,pigment);
        surface=mix(surface,(crowns.sky*standFlux+canopyBeam*crowns.beam)*pigment,stand);
    }
    return surface;
}
