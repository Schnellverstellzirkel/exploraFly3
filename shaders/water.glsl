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

// Split the slope tensor along the plane of incidence and across it. Tilt
// in the former direction changes reflection elevation by twice that angle.
// The latter changes azimuth by twice the tilt times the view cosine.
vec2 projectedSlopes(vec3 ray,Ripples waves) {
    vec2 v=ray.xy;
    float d=dot(v,breeze.xy);
    float t=(d*d+5.e-9)/(dot(v,v)*dot(breeze.xy,breeze.xy)+1.e-8);
    float a=mix(1.-waves.alongShare,waves.alongShare,clamp(t,0.,1.));
    return waves.unresolved*vec2(a,1.-a);
}

// Visible-area average over Gaussian slopes. Transverse slopes change
// the incidence cosine through the length of the normal. Recover exact
// Fresnel at zero variance. See research/lakewater/roughness.py.
float facetFresnel(float c,vec2 variance) {
    vec2 v=min(variance,vec2(.0625));
    float s=sqrt(v.x);
    float k=1.30+c/max(.00001,c+.536*s)+11.44*s;
    float mean=sqrt(c*c+v.x*k)-4.54*v.x;
    return fresnelWater(mean*(1.+.5*(v.x-v.y)));
}

// A clipped sample can only give its original weight back to the central
// ray. The minimum hit distance in each mip guards against foreground
// terrain leaking in front of the water crossing.
vec3 mirrorLight(vec2 uv,float lod,float dist,vec3 fallback) {
    vec2 edge=min(uv,1.-uv);
    float inside=smoothstep(0.,.015,min(edge.x,edge.y));
    vec4 s=textureLod(mirror,uv,lod);
    float behind=smoothstep(.92*dist,1.02*dist,s.a);
    return mix(fallback,s.rgb,inside*behind);
}

vec3 sampleReflection(vec3 ray,vec3 reflected,vec2 variance,vec3 skyFallback,
                      inout float virtualDepth) {
    float dist=virtualDepth;
    vec3 flatRay=vec3(ray.xy,-ray.z);
    vec4 rc=project(mirrorLens,flatRay);
    if(rc.w<=.001)return skyFallback;
    float invW=1./rc.w;
    vec2 centre=.5+.5*rc.xy*invW;
    vec2 edge=min(centre,1.-centre);
    float valid=smoothstep(0.,.02,min(edge.x,edge.y));
    if(valid<=0.)return skyFallback;

    vec4 object=textureLod(mirror,centre,.35);
    virtualDepth=mix(dist,max(dist,object.a),valid);
    float freePath=clamp(1.-dist/max(1.,object.a),0.,1.);
    // Use the mirror projection's Jacobian so roll, zoom and aspect affect
    // both resolved and unresolved waves in exactly the same coordinates.
    float c=clamp(-ray.z,.0,1.);
    float h=length(ray.xy);
    vec2 forward=h>1.e-4?ray.xy/h:vec2(1.,0.);
    vec3 v=vec3(-c*forward,h);
    vec3 u=vec3(-forward.y,forward.x,0.);
    vec4 rv=project(mirrorLens,v);
    vec4 ru=project(mirrorLens,u);
    vec2 dv=(rv.xy-rc.xy*(rv.w*invW))*(.5*invW*freePath);
    vec2 du=(ru.xy-rc.xy*(ru.w*invW))*(.5*invW*freePath);
    vec2 size=vec2(textureSize(mirror,0));
    vec2 sigma=sqrt(variance);
    vec2 stepV=dv*(2.*sigma.x);
    vec2 stepH=du*(2.*c*sigma.y);
    float pxV=length(stepV*size);
    float pxH=length(stepH*size);
    // If projected angular spread exceeds the footprint of the samples
    // below, zoom can throw a crest across a whole mountain silhouette.
    // Progressively limit the offset in that case, allowing a wider
    // excursion along the direction with extra taps.
    float tilt=dot(v,reflected)*inversesqrt(1.+pxV*pxV/(72.*72.));
    float turn=dot(u,reflected)*inversesqrt(1.+pxH*pxH/(36.*36.));
    vec2 delta=dv*tilt+du*turn;
    // Bound excursions outside a zoomed mirror continuously, without
    // snapping individual off-screen normals back to the flat ray.
    vec2 bound=max(edge,vec2(.06));
    vec2 ratio=delta/bound;
    float scale=inversesqrt(1.+dot(ratio,ratio));
    vec2 base=centre+delta*scale;
    // Looking along the surface exposes the slopes facing the eye. A
    // negative reflected elevation cannot see sky below the horizon.
    // Approximate the shift toward these visible slopes and shorten the
    // kernel at the horizon, allowing for the mip under each outer tap.
    float more=smoothstep(3.,7.,pxV);
    float spacing=smoothstep(.5,1.5,pxV)*inversesqrt(.5+.5*more+pxV*pxV/100.);
    float rise=c/max(h,.001)+tilt*scale;
    float width=2.*sigma.x*spacing;
    float meanRise=sqrt(rise*rise+2.25*width*width);
    base+=max(0.,meanRise-rise)*dv;
    width=min(width,meanRise/(1.65+more));

    // The texture has four levels. A trilinear footprint at the minor
    // radius plus a binomial quadrature along elevation keeps the samples
    // overlapping, including past the coarsest level. Continuously extend
    // the three-point rule to five points without losing the central ray.
    float lod=clamp(.5*log2(1.+max(3.*pxH*pxH,.68*pxV*pxV)),.56,3.);
    vec3 middle=mirrorLight(base,lod,dist,object.rgb);
    vec3 light=middle;
    if(pxV>.5) {
        vec2 stepUV=dv*width;
        vec3 pair=mirrorLight(base-stepUV,lod,dist,middle)
                 +mirrorLight(base+stepUV,lod,dist,middle);
        light=.5*middle+.25*pair;
        if(more>0.) {
            vec3 outer=mirrorLight(base-2.*stepUV,lod,dist,middle)
                      +mirrorLight(base+2.*stepUV,lod,dist,middle);
            light+=(.0625*more)*(outer-2.*middle);
        }
    }
    return mix(skyFallback,light,valid);
}

// Band-limited cellular lacy sea-foam web in [0, 1] using fetch.glsl's waveNoise
// (zero extra texture fetches, smooth mean convergence across altitude).
float foamLace(vec2 wpos,float mpp,vec2 drift) {
    float aa0=1.-smoothstep(2.0,8.0,mpp);
    float aa1=1.-smoothstep(.55,2.4,mpp);
    float aa2=1.-smoothstep(.18,.80,mpp);
    vec2 q=wpos+drift;
    float n0=aa0>0.?mix(.5,waveNoise(q*(1./6.4)),aa0):.5;
    vec2 warp=vec2(n0-.5,aa0>0.?mix(.5,waveNoise(q*(1./6.4)+vec2(19.3,7.1)),aa0)-.5:0.)*2.6;
    float r1=.5;
    if(aa1>0.) {
        float n1=waveNoise((q+warp)*(1./2.2));
        float web1=1.-abs(2.*n1-1.);
        r1=mix(.5,web1*web1,aa1);
    }
    float r2=.5;
    if(aa2>0.) {
        float n2=waveNoise((q+warp*.5)*(1./.85)+vec2(5.7,-11.4));
        float web2=1.-abs(2.*n2-1.);
        r2=mix(.5,web2,aa2);
    }
    return clamp(.42*n0+.40*r1+.32*r2-.07,0.,1.);
}

// #35 Shoreline wave-runup surf collar, multi-band shoaling breakers & receding swash foam.
float shoreSurf(vec2 wpos,WaterSite site,float depth,float seaOpen,float windSpeed,float seaGain,float mpp,out float surfThick) {
    surfThick=0.;
    float shoreDist=max(0.,site.metres);
    float windNorm=clamp(windSpeed*(1./4.8),0.,2.2);
    // Un-depth-damped coastal wave exposure: sheltered fjord walls have low site.wind
    // and short reach; exposed ocean headlands receive refracted swell even on lee sides.
    float effReach=max(site.reach,seaOpen*.55*smoothstep(.58,.92,site.wind));
    float limitEst=clamp(depth*(1./max(.25,.56*windNorm*max(site.wind,.2))),0.,1.);
    float offshoreGain=limitEst>.25?seaGain/limitEst:0.;
    float rawExp=windNorm*site.wind*mix(.16,1.,effReach);
    float exposure=clamp(mix(rawExp,max(rawExp*.78,offshoreGain*.85),smoothstep(.25,.60,limitEst)),0.,1.35);
    exposure*=seaOpen;
    if(exposure<=.02)return 0.;

    float openSurf=smoothstep(.18,.68,exposure);
    float aaSet=1.-smoothstep(12.,48.,mpp);
    float aaMacro=1.-smoothstep(6.,24.,mpp);
    float aaMed=1.-smoothstep(2.,9.,mpp);
    float t=options.x;
    // Multi-scale alongshore wave-set grouping breaks concentric bands into natural
    // staggered 25-60 m ocean surf segments.
    float setGrp=aaSet>0.?mix(.5,waveNoise(wpos*(1./46.)+vec2(t*.04,-t*.03)+vec2(31.2,17.8)),aaSet):.5;
    float macro=aaMacro>0.?mix(.5,waveNoise(wpos*(1./22.)+vec2(t*.08,-t*.06)),aaMacro):.5;
    float med=aaMed>0.?mix(.5,waveNoise(wpos*(1./8.5)+vec2(-t*.18,t*.12)+vec2(13.7,4.2)),aaMed):.5;

    // 1. Shore-contact swash / cliff-splash collar hugging the wet-dry seam.
    // Calm sheltered fjords stay a delicate, wispy 0.3-0.8 m shoreline thread;
    // exposed Skye basalt cliffs & ocean beaches develop lively surging collars.
    float dCollar=mix(max(depth,.38*shoreDist),depth,openSurf);
    float cliffBoost=1.+.48*openSurf*smoothstep(.25,.75,site.slope);
    float runupPulse=.20*sin(.55*t+4.2*macro+2.4*setGrp);
    float collarDepth=(mix(.42,1.65,openSurf)*cliffBoost)*mix(.70,1.28,macro)+runupPulse*(.12+.65*openSurf);
    float collar=1.-smoothstep(.04,max(.20,collarDepth),dCollar);
    float approxWidth=max(.34,collarDepth/max(site.slope,.12));
    float threadAA=clamp(approxWidth/max(mpp*.90,approxWidth),0.,1.);
    float alongBreak=mix(smoothstep(.32,.80,med*.62+macro*.38),smoothstep(.10,.55,med*.5+macro*.5),openSurf);
    float collarFoam=collar*mix(.30,.92,openSurf)*mix(.28,1.,alongBreak)*threadAA;

    // 2. Multi-band shoaling wave trains advancing shoreward (exposed coasts).
    float breakerFoam=0.,swashVeil=0.;
    if(openSurf>.01&&depth<4.8) {
        float slopeScale=mix(1.55,2.28,clamp(site.slope*2.4,0.,1.));
        float shoal=sqrt(shoreDist+1.6)*slopeScale;
        float phase=shoal*2.65+t*1.12+4.2*(setGrp-.5)+2.8*(macro-.5)+1.15*(med-.5);
        float kPhase=2.65*slopeScale*(.5*inversesqrt(shoreDist+1.6));
        float bandAA=1.-smoothstep(.16,.58,mpp*kPhase*(1./6.2831853));
        float u=fract(phase*(1./6.2831853));
        // Asymmetric plunging bore: sharp shoreward roller front + trailing swash wake.
        float lead=smoothstep(.85,.99,u);
        float trail=1.-smoothstep(0.,.54,u);
        float bore=mix(.28,max(lead,trail),bandAA);
        float crestCore=mix(.14,max(smoothstep(.90,.995,u),1.-smoothstep(0.,.18,u)),bandAA);
        float outerLimit=1.8+1.9*exposure;
        float zone=smoothstep(.04,.30,depth)*(1.-smoothstep(outerLimit*.60,outerLimit+1.0,depth));
        // Wave-set grouping causes outer breakers to peak and taper organically alongshore.
        float setAmp=mix(.45,1.25,smoothstep(.15,.85,setGrp*.65+macro*.35));
        breakerFoam=zone*openSurf*(.40*bore+.60*crestCore)*setAmp;
        swashVeil=zone*openSurf*.46*(1.-smoothstep(.4,outerLimit+.5,depth))*mix(.65,1.15,macro);
    }

    float raw=max(collarFoam,max(breakerFoam,swashVeil));
    if(raw<=.005)return 0.;
    float lace=foamLace(wpos,mpp,vec2(-t*.22,t*.14));
    float activeCore=max(collarFoam*.85,breakerFoam*.92);
    float dense=smoothstep(.38,.78,activeCore+(lace-.5)*.45);
    float lacy=smoothstep(.26,.78,lace+.52*raw-.20)*clamp(raw*1.35,0.,1.);
    surfThick=clamp(dense,0.,1.);
    return clamp(max(lacy,dense*.94),0.,.94);
}

// #36 Wind-driven open-sea whitecaps & breaking wave crests (Monahan Stage A/B).
// Uses ripple.breaker from gravity-wave bands 0-2: Stage-A frothy spilling crest
// cores surrounded by wider Stage-B translucent lacy bubble-foam skirts.
float seaWhitecaps(vec2 uvWind,WaterSite site,float depth,float windSpeed,float seaGain,
                   float breaker,float mpp,out float capThick) {
    capThick=0.;
    float capAA=1.-smoothstep(2.8,10.5,mpp);
    if(capAA<=0.||breaker<1.67||depth<3.2)return 0.;
    float breakEnv=smoothstep(.58,1.20,seaGain)*smoothstep(.34,.75,site.reach)
                  *smoothstep(3.0,5.4,windSpeed*site.wind)*smoothstep(3.2,8.5,depth);
    if(breakEnv<=.01)return 0.;

    // Monahan Stage-A (active spilling crest) + wider Stage-B (lacy foam skirt).
    float thresh=mix(2.85,2.25,breakEnv);
    float skirtShape=smoothstep(thresh-.58,thresh+.55,breaker);
    if(skirtShape<=.01)return 0.;
    float coreShape=smoothstep(thresh+.05,thresh+.98,breaker);

    // Multi-scale lacy foam filigree stretched cross-wind along the breaking crest.
    float drift=-.38*windSpeed*options.x;
    vec2 wq=vec2(uvWind.x+drift,uvWind.y);
    float aa0=1.-smoothstep(1.6,7.0,mpp);
    float aa1=1.-smoothstep(.45,2.4,mpp);
    float aa2=1.-smoothstep(.16,.80,mpp);
    float n0=aa0>0.?mix(.5,waveNoise(wq*vec2(1./5.2,1./10.5)),aa0):.5;
    float r1=.5;
    if(aa1>0.) {
        float n1=waveNoise(wq*vec2(1./2.0,1./3.8)+vec2(n0*1.6,7.3));
        float w1=1.-abs(2.*n1-1.);
        r1=mix(.5,w1*w1,aa1);
    }
    float r2=.5;
    if(aa2>0.) {
        float n2=waveNoise(wq*vec2(1./.72,1./1.25)+vec2(13.1,-5.4));
        float w2=1.-abs(2.*n2-1.);
        r2=mix(.5,w2,aa2);
    }
    float lace=clamp(.36*n0+.44*r1+.32*r2-.08,0.,1.);
    // Stage-B translucent lacy foam skirt eliminates hard-edged white dot look.
    float stageB=smoothstep(.26,.76,lace+.42*skirtShape-.16)*skirtShape*.54;
    // Stage-A aerated spilling crest core carved organically by cellular lace.
    float stageA=smoothstep(.28,.82,coreShape*1.05+(lace-.45)*.55)*coreShape*.86;
    float vis=mix(.52,1.,breakEnv)*capAA;
    capThick=stageA*vis;
    return clamp(max(stageB,stageA)*vis,0.,.86);
}

// Only some of the converging water carries bubbles. Use one narrow
// filament inside the broader slick already computed for the wave spectrum.
float langmuirWindrows(vec2 uvWind,float windSpeed,float langGain,float mpp,float convergence) {
    if(convergence<.01)return 0.;
    vec2 q=uvWind-vec2(.035*windSpeed*options.x,0.);
    float patchiness=waveNoise(q*vec2(1./22.,1./6.)+vec2(43.7,19.1));
    float material=smoothstep(.48,.82,patchiness)*smoothstep(.52,1.02,langGain);
    if(material<=0.)return 0.;
    float breakup=.5;
    if(mpp<1.6)breakup=mix(.5,waveNoise(q*vec2(1./2.5,1./.9)),1.-smoothstep(.2,1.6,mpp));
    return .023*material*convergence*breakup;
}

vec3 water(vec3 p,vec3 ray,float footprint,float level,out float historyDistance){
    vec2 cell=gridPoint(grid,p.xy);
    // Evaluate terrain occlusion before wave intermediates are live.
    float axial=max(.1,dot(lens.forward.xyz,ray));
    float sunlight=waterLight(occlusion,cell,level,ray,footprint*axial*sqrt(axial));
    float mpp=footprint*inversesqrt(max(.18,-ray.z));
    WaterSite site=basinAt(cell);
    float span=footprint*axial*sqrt(axial)/max(.005,-ray.z);
    float convergence;
    vec4 gain=waveGain(cell,site,true,span,convergence);
    // Collapse wave-band gains immediately so gain dies before ripples/glint/column.
    float seaGain=.35*gain.x+.50*gain.y+.35*gain.z;
    float langGain=.5*(gain.y+gain.z);
    // Resolve wave geometry against the projected pixel area. Keep the
    // original cross-ray footprint for the glint kernel and bed filtering.
    float waveFootprint=footprint*inversesqrt(max(.025,-ray.z));
    Ripples ripple=ripples(p.xy,waveFootprint,gain);
    ripple.mpp=mpp;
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
    vec2 spread=projectedSlopes(ray,ripple);
    vec3 skyReturn=skyFallback;
    if(share>0.) {
        vec3 image=sampleReflection(ray,reflected,spread,skyFallback,virtualDepth);
        skyReturn=mix(skyFallback,image,share);
    }
    float f=facetFresnel(nv,spread);
    float viewSky=textureLod(climate,gridUv(grid,cell),0.).b;
    vec3 skyFlux=cloudAmbient(p.xy,level)*mix(.12,1.,viewSky);
    vec3 directIn=beam*max(0.,sun.z)*(1.-fresnelWater(sun.z))/pi;
    vec3 incoming=.933542*skyFlux+directIn;
    float directLum=dot(directIn,vec3(.2126,.7152,.0722));
    float totalLum=dot(incoming,vec3(.2126,.7152,.0722));
    float directShare=directLum/max(totalLum,1.e-6);
    vec3 body=waterColumn(cell,level,site,nv,incoming,ray,n,mpp,sigma2,directShare);

    // Only the marine part of a basin supports persistent bubble foam.
    // The survey places several inland waters on the zero plane too.
    float depth=depthAt(site);
    float windSpeed=length(breeze.xy);
    float foam=0.,thick=0.;
    if(windSpeed>.05&&(depth<5.8||(site.reach>.34&&mpp<12.))) {
        vec2 wpos=cell*grid.eye.w;
        float surfThick=0.,capThick=0.;
        float marine=marineFraction(cell,level);
        float surfFoam=depth<5.8?shoreSurf(wpos,site,depth,marine,windSpeed,seaGain,mpp,surfThick):0.;
        float capFoam=0.,langFoam=0.;
        if(marine>0.&&site.reach>.34&&mpp<12.) {
            vec2 windDir=breeze.xy/windSpeed;
            vec2 uvWind=vec2(dot(wpos,windDir),dot(wpos,vec2(-windDir.y,windDir.x)));
            capFoam=marine*seaWhitecaps(uvWind,site,depth,windSpeed,seaGain,ripple.breaker,mpp,capThick);
            float exposed=smoothstep(.4,.82,site.reach)*smoothstep(8.,18.,depth)
                         *smoothstep(3.,5.2,windSpeed*site.wind);
            langFoam=marine*langmuirWindrows(uvWind,windSpeed,langGain,mpp,convergence*exposed);
        }
        foam=clamp(max(surfFoam,max(capFoam,langFoam))+.25*min(surfFoam,capFoam),0.,.95);
        thick=max(surfThick,capThick);
    }

    // The reflected scene moves with its virtual image behind the plane.
    // Retain surface motion for opaque water, foam, and near wave detail.
    // Halve the reflected image weight at 0.045 rad RMS longitudinal slope.
    float history=share*smoothstep(.04,.22,f)*smoothstep(40.,95.,length(p))*(1.-foam);
    historyDistance=1./mix(1./max(.001,length(p)),1./max(.001,virtualDepth),
                           history/(1.+500.*spread.x));
    vec3 surface=mix(body,skyReturn,f)+beam*specular;
    if(foam>0.) {
        // Physically shaded aerated sea foam: sunlit white-cream in direct beam
        // (respecting mountain, cloud & aircraft shadows), cool sky-tinted grey
        // in shadow, thicker fresh crests brighter than translucent lacy froth.
        vec3 foamAlbedo=mix(vec3(.68,.75,.79),vec3(.84,.86,.87),thick);
        vec3 foamN=normalize(vec3(-ripple.slope*.40,1.));
        float sunWrap=max(dot(foamN,sun.xyz),.24*max(0.,sun.z));
        vec3 foamRad=foamAlbedo*(.92*skyFlux+beam*(sunWrap/pi));
        float wetSpec=(1.-.85*thick)*f*.18;
        vec3 foamLit=mix(foamRad,skyReturn,wetSpec);
        surface=mix(surface,foamLit,foam);
    }
    return surface;
}
