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
float shoreSurf(vec2 wpos,WaterSite site,float depth,float level,float windSpeed,float seaGain,float mpp,out float surfThick) {
    surfThick=0.;
    float shoreDist=max(0.,site.metres);
    float seaOpen=level==0.?1.:0.;
    float windNorm=clamp(windSpeed*(1./4.8),0.,2.2);
    // Un-depth-damped coastal wave exposure: sheltered fjord walls have low site.wind
    // and short reach; exposed ocean headlands receive refracted swell even on lee sides.
    float effReach=max(site.reach,seaOpen*.55*smoothstep(.58,.92,site.wind));
    float limitEst=clamp(depth*(1./max(.25,.56*windNorm*max(site.wind,.2))),0.,1.);
    float offshoreGain=limitEst>.25?seaGain/limitEst:0.;
    float rawExp=windNorm*site.wind*mix(.16,1.,effReach);
    float exposure=clamp(mix(rawExp,max(rawExp*.78,offshoreGain*.85),smoothstep(.25,.60,limitEst)),0.,1.35);
    if(level>0.)exposure*=.42*smoothstep(.04,.45,site.reach);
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
    if(capAA<=0.||breaker<.55||depth<3.2)return 0.;
    float breakEnv=smoothstep(.58,1.20,seaGain)*smoothstep(.34,.75,site.reach)
                  *smoothstep(3.0,5.4,windSpeed*site.wind)*smoothstep(3.2,8.5,depth);
    if(breakEnv<=.01)return 0.;

    // Monahan Stage-A (active spilling crest) + wider Stage-B (lacy foam skirt).
    float thresh=mix(2.20,1.44,breakEnv);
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

// #37 Subtle, altitude-filtered Langmuir circulation downwind foam windrows.
float langmuirWindrows(vec2 uvWind,WaterSite site,float depth,float windSpeed,float langGain,float mpp) {
    float langAA=1.-smoothstep(3.0,13.0,mpp);
    if(langAA<=0.||depth<8.||site.wind<.52)return 0.;
    // Real Langmuir vortices require open-water fetch & depth >= 8-18 m (keeps
    // shallow turquoise coastal shelves clear of deep-water windrow foam).
    float langEnv=smoothstep(.40,.82,site.reach)*smoothstep(.52,.86,site.wind)
                 *smoothstep(3.0,5.2,windSpeed*site.wind)*smoothstep(8.,18.,depth)
                 *smoothstep(.52,1.02,langGain)*langAA;
    if(langEnv<=.01)return 0.;

    float drift=-.18*windSpeed*options.x;
    float u=uvWind.x+drift,v=uvWind.y;
    // Lateral eddy meander creates realistic converging/bifurcating Y-junctions.
    float meander=(waveNoise(vec2(u*(1./195.),v*(1./90.))+vec2(11.3,5.9))-.5)*14.;
    float vw=v+meander;
    // Narrow physical micro-bubble convergence ribbons (~1.5-2.5 m wide, spaced
    // ~28 m + ~17 m cross-wind), gently widened with mpp for clean distant AA.
    float halfW=clamp(.062+.018*mpp,.062,.15);
    float psi1=waveNoise(vec2(u*(1./220.),vw*(1./28.))+vec2(3.1,17.4))-.5;
    float s1=1.-smoothstep(0.,halfW,abs(psi1));
    float s2=0.;
    float aaFine=1.-smoothstep(1.6,6.8,mpp);
    if(aaFine>0.) {
        float psi2=waveNoise(vec2((u+drift*.15)*(1./120.),vw*(1./17.))+vec2(27.4,9.2))-.5;
        float t2=1.-smoothstep(0.,halfW*.92,abs(psi2));
        s2=t2*t2*aaFine;
    }
    float row=max(s1*s1,.58*s2);
    if(row<=.01)return 0.;
    float patchMod=smoothstep(.24,.74,waveNoise(vec2(u*(1./150.),v*(1./54.))+vec2(43.7,19.1)));
    // Crisp cellular micro-bubble filigree up close prevents any foggy appearance.
    float aaLace=1.-smoothstep(.30,1.8,mpp);
    float micro=.70;
    if(aaLace>0.) {
        float m1=waveNoise(vec2(u*(1./1.8),v*(1./.85))+vec2(7.9,2.3));
        float m2=waveNoise(vec2(u*(1./.65),v*(1./.38))+vec2(19.4,-8.1));
        float w1=1.-abs(2.*m1-1.);
        float w2=1.-abs(2.*m2-1.);
        micro=mix(.70,clamp(.55*w1*w1+.55*w2-.08,0.,1.),aaLace);
    }
    return clamp(.22*langEnv*row*patchMod*micro,0.,.17);
}

vec3 water(vec3 p,vec3 ray,float footprint,float level,out float historyDistance){
    vec2 cell=gridPoint(grid,p.xy);
    // Evaluate terrain occlusion before wave intermediates are live.
    float axial=max(.1,dot(lens.forward.xyz,ray));
    float sunlight=waterLight(occlusion,cell,level,ray,footprint*axial*sqrt(axial));
    float mpp=footprint*inversesqrt(max(.18,-ray.z));
    WaterSite site=basinAt(cell);
    vec4 gain=waveGain(cell,site,true);
    // Collapse wave-band gains immediately so gain dies before ripples/glint/column.
    float seaGain=.35*gain.x+.50*gain.y+.35*gain.z;
    float langGain=.5*(gain.y+gain.z);
    Ripples ripple=ripples(p.xy,mpp,gain);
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
    float viewSky=textureLod(climate,gridUv(grid,cell),0.).b;
    vec3 skyFlux=cloudAmbient(p.xy,level)*mix(.12,1.,viewSky);
    vec3 directIn=beam*max(0.,sun.z)*(1.-fresnelWater(sun.z))/pi;
    vec3 incoming=.933542*skyFlux+directIn;
    float directLum=dot(directIn,vec3(.2126,.7152,.0722));
    float totalLum=dot(incoming,vec3(.2126,.7152,.0722));
    float directShare=directLum/max(totalLum,1.e-6);
    vec3 body=waterColumn(cell,level,site,nv,incoming,ray,n,mpp,sigma2,directShare);

    // Physical marine foam (#35 surf, #36 whitecaps, #37 Langmuir windrows).
    // Single fast-path gate skips 90%+ of deep sheltered fjord pixels in one branch.
    float depth=depthAt(site);
    float windSpeed=length(breeze.xy);
    float foam=0.,thick=0.;
    if(windSpeed>.05&&(depth<5.8||(site.reach>.34&&mpp<12.))) {
        vec2 wpos=cell*grid.eye.w;
        float surfThick=0.,capThick=0.;
        float surfFoam=depth<5.8?shoreSurf(wpos,site,depth,level,windSpeed,seaGain,mpp,surfThick):0.;
        float capFoam=0.,langFoam=0.;
        if(site.reach>.34&&mpp<12.) {
            vec2 windDir=breeze.xy/windSpeed;
            vec2 uvWind=vec2(dot(wpos,windDir),dot(wpos,vec2(-windDir.y,windDir.x)));
            capFoam=seaWhitecaps(uvWind,site,depth,windSpeed,seaGain,ripple.breaker,mpp,capThick);
            langFoam=langmuirWindrows(uvWind,site,depth,windSpeed,langGain,mpp);
        }
        foam=clamp(max(surfFoam,max(capFoam,langFoam))+.25*min(surfFoam,capFoam),0.,.95);
        thick=max(surfThick,capThick);
    }

    // The reflected scene moves with its virtual image behind the plane.
    // Reproject at that distance when it dominates. Retain the surface
    // motion for opaque water, foam, and close wave detail.
    historyDistance=1./mix(1./max(.001,length(p)),1./max(.001,virtualDepth),
                           share*smoothstep(.04,.22,f)*smoothstep(40.,95.,length(p))*(1.-foam));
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
