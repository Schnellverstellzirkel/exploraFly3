layout(binding=10) uniform sampler2D mirror;
layout(binding=11) uniform sampler2DArray sea;
#include "basins.glsl"
#include "fetch.glsl"
#include "wateroptics.glsl"
#include "ripples.glsl"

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

vec3 projectMirror(vec3 reflected){
    vec4 r=project(mirrorLens,reflected);
    if(r.w<=1.e-3)return vec3(0.,0.,-1.);
    return vec3(.5+.5*r.xy/r.w,r.w);
}

float mirrorBorder(vec3 u){
    if(u.z<=0.)return 0.;
    vec2 edge=min(u.xy,1.-u.xy);
    return smoothstep(0.,.02,min(edge.x,edge.y));
}

// Guard each tap against leaving the mirror frustum or pulling a closer
// piece of shore/cliff in front of the water crossing.
vec4 sampleMirrorTap(vec2 uv,float lod,float dist){
    vec2 edge=min(uv,1.-uv);
    float inside=smoothstep(0.,.015,min(edge.x,edge.y));
    if(inside<=0.)return vec4(0.);
    vec4 s=textureLod(mirror,uv,lod);
    float behind=smoothstep(.92*dist,1.02*dist,s.a);
    return vec4(s.rgb,1.)*(inside*behind);
}

vec3 sampleReflection(vec3 p,vec3 ray,vec3 reflected,float sigma2,float alongShare,float mpp,vec3 skyFallback,inout float virtualDepth){
    float dist=length(p);
    vec3 flatReflection=vec3(ray.xy,-ray.z);
    vec4 rc=project(mirrorLens,flatReflection);
    if(rc.w<=1.e-3)return skyFallback;
    float invW=1./rc.w;
    vec3 centre=vec3(.5+.5*rc.xy*invW,rc.w);
    float centreValid=mirrorBorder(centre);
    if(centreValid<=0.)return skyFallback;
    // The mirror holds radiance and the distance to the reflected object.
    // Avoid pulling a nearby piece of shore into a distant patch of water.
    vec4 object=textureLod(mirror,centre.xy,0.);
    virtualDepth=mix(dist,max(dist,object.a),centreValid);
    float leeway=clamp(1.-dist/max(1.,object.a),0.,1.);
    vec3 uv=projectMirror(reflected);
    float uvValid=mirrorBorder(uv);
    // A distant pixel covers many different facets. Keep its reflection
    // centred on the plane as the footprint grows. The wave normal still
    // drives glints, Fresnel and the near-field reflection.
    vec2 mirrorDims=vec2(textureSize(mirror,0));
    vec2 delta=(uv.xy-centre.xy)*(leeway*uvValid);
    vec2 texels=delta*mirrorDims;
    float distant=smoothstep(.25,3.,mpp);
    float limit=1.5;
    float attenuation=inversesqrt(1.+distant*distant*dot(texels,texels)/(limit*limit));
    vec2 baseUv=centre.xy+delta*attenuation;

    // Unresolved water roughness is strongly anisotropic at grazing fjord angles:
    // azimuthal spread scales with cos(theta_i) = -ray.z while elevation spread
    // stays full strength. Keep horizontal mountain silhouettes crisp while
    // retaining physically grounded vertical shimmer.
    float c=clamp(-ray.z,.01,1.);
    float hlen=length(ray.xy);
    vec2 fxy=hlen>1.e-4?ray.xy/hlen:vec2(1.,0.);
    vec2 rxy=vec2(-fxy.y,fxy.x);
    vec3 tv=vec3(-c*fxy,hlen);
    vec3 th=vec3(rxy,0.);
    vec2 windDir=dot(breeze.xy,breeze.xy)>0.?normalize(breeze.xy):vec2(1.,0.);
    float dv=dot(fxy,windDir),dh=dot(rxy,windDir);
    float along=clamp(alongShare,.5,.93);
    float sigmaV=sqrt(max(0.,sigma2*mix(1.-along,along,dv*dv)));
    float sigmaH=sqrt(max(0.,sigma2*mix(1.-along,along,dh*dh)));
    // Project the elevation and azimuth tangents through mirrorLens so roll,
    // pitch, zoom and aspect stay exact.
    vec4 rv=project(mirrorLens,tv);
    vec4 rh=project(mirrorLens,th);
    vec2 duvV=.5*(rv.xy-rc.xy*(rv.w*invW))*invW;
    vec2 duvH=.5*(rh.xy-rc.xy*(rh.w*invW))*invW;
    vec2 stepV=duvV*(.65*leeway*sigmaV);
    vec2 stepH=duvH*(.65*leeway*c*sigmaH);
    float pxV=length(stepV*mirrorDims);
    float pxH=length(stepH*mirrorDims);

    // Choose mip level from the narrow (horizontal) axis plus a gentle floor so
    // rough open ocean stays ghost-free without smearing fjord ridges to mip 3.
    float lodH=.5*log2(1.+.25*pxH*pxH);
    float lodV=min(2.5,max(lodH,log2(max(1.,pxV*.16))));
    // Integrate over neighbouring mirror samples even in still water.
    // The projected ridge may move by a fraction of a texel per frame.
    lodV=max(lodV,.64+.48*smoothstep(1800.,5200.,object.a));
    vec3 reflectedColor;
    float weight=smoothstep(1.25,3.,pxV)*(1.-smoothstep(14.,20.,pxV))
                *(1.-smoothstep(1.5,2.,lodH));
    vec4 acc=sampleMirrorTap(baseUv,lodV,dist);
    if(weight>0.){
        vec2 span=stepV*(.85*weight);
        acc=.5*acc+.25*(sampleMirrorTap(baseUv-span,lodV,dist)
                       +sampleMirrorTap(baseUv+span,lodV,dist));
    }
    // A clipped tap gives its weight back to the undistorted ray.
    // Normalizing by the surviving fraction amplifies a vanishing sliver
    // of foreground into a full-strength reflection at the shoreline.
    reflectedColor=acc.rgb+(1.-acc.a)*object.rgb;
    return mix(skyFallback,reflectedColor,centreValid);
}

vec3 water(vec3 p,vec3 ray,float footprint,float level,out float historyDistance){
    vec2 cell=gridPoint(grid,p.xy);
    // Evaluate terrain occlusion before wave intermediates are live.
    float axial=max(.1,dot(lens.forward.xyz,ray));
    float sunlight=waterLight(occlusion,cell,level,ray,footprint*axial*sqrt(axial));
    float mpp=footprint*inversesqrt(max(.18,-ray.z));
    WaterSite site=basinAt(cell);
    Ripples ripple=ripples(p.xy,mpp,waveGain(cell,site,true));
    vec3 n=normalize(vec3(-ripple.slope,1.));
    float sigma2=ripple.unresolved;
    float nv=clamp(dot(n,-ray),0.,1.);
    vec3 reflected=reflect(ray,n);
    float halfPixel=.5*footprint*dot(lens.forward.xyz,ray)/max(.001,length(p));
    float specular=sunlight>0.?sunReflection(n,-ray,nv,ripple,reflected,halfPixel):0.;
    reflected.z=abs(reflected.z);
    float terrainShadow=cloudLight(p.xy,level)*sunlight*planeShade(aircraftMap,p,n);
    vec3 beam=direct.rgb*terrainShadow;
    vec3 skyFallback=skyAt(reflected);
    float share=options.w*(1.-smoothstep(.75,4.+footprint,abs(level-options.z)));
    float virtualDepth=length(p);
    vec3 skyReturn=share>0.?mix(skyFallback,sampleReflection(p,ray,reflected,sigma2,ripple.alongShare,mpp,skyFallback,virtualDepth),share):skyFallback;
    float f=fresnelWater(sqrt(nv*nv+sigma2*.85));
    // The reflected scene moves with its virtual image behind the plane.
    // Reproject at that distance when it dominates. Retain the surface
    // motion for opaque water and close wave detail.
    historyDistance=1./mix(1./max(.001,length(p)),1./max(.001,virtualDepth),
                           share*smoothstep(.04,.22,f)*smoothstep(40.,95.,length(p)));
    float viewSky=textureLod(climate,gridUv(grid,cell),0.).b;
    vec3 skyFlux=cloudAmbient(p.xy,level)*mix(.12,1.,viewSky);
    vec3 incoming=.933542*skyFlux+beam*max(0.,sun.z)*(1.-fresnelWater(sun.z))/pi;
    vec3 body=waterColumn(cell,level,site,nv,incoming,ray,n,mpp,sigma2);
    return mix(body,skyReturn,f)+beam*specular;
}
