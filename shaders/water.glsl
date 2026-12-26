layout(binding=10) uniform sampler2D mirror;
layout(binding=11) uniform sampler2DArray sea;
#include "basins.glsl"
#include "fetch.glsl"
#include "wateroptics.glsl"
struct Ripples { vec2 slope; float unresolved; };

Ripples ripples(vec2 p,float mpp,vec4 gain) {
    vec2 g=vec2(0.);
    float variance=0.;
    for(int i=0;i<4;i++) {
        vec4 band=waterBands[i]; // cos, sin, reciprocal period, mean-square slope
        float lod=log2(max(1.e-6,mpp*128.*band.z));
        float amp=gain[i];
        if(lod>=5.||amp==0.){variance+=band.w*amp*amp;continue;}
        mat2 orientation=mat2(band.xy,vec2(-band.y,band.x));
        vec2 uv=waveUv(i,p);
        vec4 r=textureLod(sea,vec3(uv,i),lod);
        float weight=1.-smoothstep(3.,5.,lod);
        g+=orientation*r.yz*(weight*amp);
        variance+=amp*amp*max(0.,mix(band.w,r.w,weight)-dot(r.yz,r.yz)*weight*weight);
    }
    return Ripples(g,variance);
}

float fresnelWater(float cosine) {
    // Air to freshwater, averaged polarizations.
    const float eta2=16./9.;
    float c=clamp(cosine,0.,1.);
    float u=c*inversesqrt(eta2-1.+c*c);
    vec2 v=u*vec2(1.,eta2);
    vec2 r=(1.-v)/(1.+v);
    return .5*dot(r,r);
}

#include "waterglint.glsl"

vec2 reflectUv(vec3 reflected){
    vec4 r=project(mirrorLens,reflected);
    return .5+.5*r.xy/max(r.w,.01);
}

vec3 water(vec3 p,vec3 ray,float footprint,float level){
    vec2 cell=gridPoint(grid,p.xy);
    float mpp=footprint*inversesqrt(max(.18,-ray.z));
    WaterSite site=basinAt(cell);
    Ripples ripple=ripples(p.xy,mpp,waveGain(cell,site,true));
    vec3 n=normalize(vec3(-ripple.slope,1.));
    float sigma2=ripple.unresolved;
    float nv=clamp(dot(n,-ray),0.,1.);
    vec3 reflected=reflect(ray,n);
    float halfPixel=.5*footprint*dot(lens.forward.xyz,ray)/max(.001,length(p));
    float specular=sunReflection(n,-ray,nv,ripple,reflected,halfPixel);
    vec3 flatReflection=vec3(ray.xy,-ray.z);
    reflected.z=abs(reflected.z);
    vec2 centre=reflectUv(flatReflection);
    vec2 uv=reflectUv(reflected);
    float terrainShadow=cloudLight(p.xy,level)*airLight(occlusion,cell,level)*planeShade(aircraftMap,p,n);
    vec3 beam=direct.rgb*terrainShadow;
    // The mirror holds radiance and the distance to the reflected object.
    // Avoid pulling a nearby piece of shore into a distant patch of water.
    vec4 object=textureLod(mirror,centre,0.);
    float leeway=clamp(1.-length(p)/max(1.,object.a),.0,1.);
    float angularScale=.25*leeway*float(textureSize(mirror,0).y)/mirrorLens.up.w;
    float lod=.5*log2(1.+sigma2*angularScale*angularScale);
    vec3 skyReturn=textureLod(mirror,mix(centre,uv,leeway),lod).rgb;
    float share=options.w*(1.-smoothstep(.75,4.+footprint,abs(level-options.z)));
    if(share<1.)skyReturn=mix(skyAt(reflected),skyReturn,share);
    float f=fresnelWater(sqrt(nv*nv+sigma2*.85));
    float viewSky=textureLod(climate,gridUv(grid,cell),0.).b;
    vec3 skyFlux=cloudAmbient(p.xy,level)*mix(.12,1.,viewSky);
    vec3 incoming=.933542*skyFlux+beam*max(0.,sun.z)*(1.-fresnelWater(sun.z))/pi;
    vec3 body=waterColumn(cell,level,site,nv,incoming,ray,n,mpp,sigma2);
    return mix(body,skyReturn,f)+beam*specular;
}
