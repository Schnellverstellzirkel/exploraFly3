layout(binding=10) uniform sampler2D mirror;
layout(binding=11) uniform sampler2DArray sea;
#include "basins.glsl"
#include "fetch.glsl"
#define WATER_CAUSTICS 1
#include "wateroptics.glsl"
#include "ripples.glsl"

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
    float inside=smoothstep(0.,.05,min(edge.x,edge.y));
    vec4 s=textureLod(mirror,uv,lod);
    float behind=smoothstep(.92*dist,1.02*dist,s.a);
    return mix(fallback,s.rgb,inside*behind);
}

vec3 sampleReflection(vec3 ray,vec3 reflected,vec2 variance,out float coverage,
                      inout float virtualDepth) {
    coverage=0.;
    float dist=virtualDepth;
    vec3 flatRay=vec3(ray.xy,-ray.z);
    vec4 rc=project(mirrorLens,flatRay);
    if(rc.w<=.001)return vec3(0.);
    float invW=1./rc.w;
    vec2 centre=.5+.5*rc.xy*invW;
    vec2 edge=min(centre,1.-centre);
    coverage=smoothstep(0.,.02,min(edge.x,edge.y));
    if(coverage<=0.)return vec3(0.);

    // A neighbouring cliff can abruptly change the distance to the
    // virtual image. Include nearby blockers in the same angular cone
    // as the rough reflection. Keep the centre sharp in calm water.
    vec2 size=vec2(textureSize(mirror,0));
    vec2 sigma=sqrt(variance);
    float radius=sigma.x*size.y/mirrorLens.up.w;
    float depthLod=clamp(.5*log2(1.+.04*radius*radius),.35,3.);
    vec4 object=textureLod(mirror,centre,depthLod);
    virtualDepth=mix(dist,max(dist,object.a),coverage);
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
    // At grazing incidence the visible facets face the eye. Weight
    // longitudinal slopes by projected area, Fresnel and masking of the
    // source. Fit their conditional means as a quadratic in the sample
    // index. The constant term moves the lobe up from the horizon.
    // See research/lakewater/visible.py for the reference integral.
    float rise=c/max(h,.001)+tilt*scale;
    float s=min(.25,sigma.x);
    float t=clamp(1.-rise/max(.001,5.5*s),0.,1.);
    float a=s*h*h;
    float shift=t*(1.342*t-.242+1.011*s)+a*(-2.057+c*(-4.866+8.206*c));
    float width=1.-t*(.374+.358*s)+a*(-.324+.927*c);
    float skew=t*(.229-.153*t)+a*(.071+.571*c);

    // Keep the lobe inside the available projection as a whole. A hard
    // clamp would repeat a single cloud at the edge across the water.
    vec2 cap=max(mix(base,1.-base,greaterThan(stepV,vec2(0.))),vec2(.01));
    vec2 excursion=stepV*(shift+1.5*width+2.25*skew)/cap;
    float r2=dot(excursion,excursion);
    vec2 spread=stepV*(smoothstep(.5,2.,pxV)*inversesqrt(sqrt(1.+r2*r2)));
    base+=dv*max(0.,-rise)+spread*shift;

    // Four levels cover the narrow axis. Extend the three-point rule
    // progressively along elevation as its projected extent grows.
    float lod=clamp(.5*log2(1.+max(3.*pxH*pxH,.68*pxV*pxV)),.56,3.);
    vec3 middle=mirrorLight(base,lod,dist,object.rgb);
    vec3 light=middle;
    if(pxV>.5) {
        float more=smoothstep(3.,7.,pxV);
        float refine=smoothstep(10.,23.,pxV);
        float spacing=mix(mix(1.2,.86,more),.55,refine);
        vec2 d=spread*(width*spacing);
        vec2 k=spread*(skew*spacing*spacing);
        vec3 pair=mirrorLight(base+k-d,lod,dist,middle)
                 +mirrorLight(base+k+d,lod,dist,middle);
        light=.47*middle+.265*pair;
        if(more>0.) {
            vec3 outer=mirrorLight(base+4.*k-2.*d,lod,dist,middle)
                      +mirrorLight(base+4.*k+2.*d,lod,dist,middle);
            light=mix(light,.30*middle+.24*pair+.11*outer,more);
            if(refine>0.) {
                vec3 mid=mirrorLight(base+9.*k-3.*d,lod,dist,middle)
                        +mirrorLight(base+9.*k+3.*d,lod,dist,middle);
                // The last downward node can pass the horizon on a
                // steep facet. Bound it at tan(half the elevation).
                float limit=max(0.,c/(1.+h)+.5*tilt*scale)/max(.001,s);
                float low=max(-limit-shift,4.*spacing*(4.*spacing*skew-width));
                vec3 tail=mirrorLight(base+spread*low,lod,dist,middle)
                         +mirrorLight(base+16.*k+4.*d,lod,dist,middle);
                light=mix(light,.22*middle+.19*pair+.12*outer+.06*mid+.02*tail,refine);
            }
        }
    }
    return light;
}

// Break up partially aerated water, filtering out narrow streaks at range.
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

// The same fetch-limited significant wave height used for displacement
// sets the breaker line. Short capillary slopes can be high in deep shelter
// without providing the energy for a white rim all around a fjord.
float shoreSurf(vec2 p,WaterSite site,float depth,float hs,float mpp,out float thick) {
    thick=0.;
    float wave=smoothstep(.055,.48,hs);
    if(wave<=0.||depth>3.1*hs)return 0.;
    float t=options.x;
    float d=max(.0,site.metres);
    float slope=max(.025,site.slope);
    float cliff=smoothstep(.12,.63,slope);
    // Groups of larger waves arrive at slightly different times along the
    // bank. Their width and breaking depth vary together.
    float group=mix(waveNoise((p+vec2(.6,-.23)*t)/28.),.5,smoothstep(7.,28.,mpp));
    float stagger=mix(waveNoise((p+vec2(-.37,.13)*t)/8.5),.5,smoothstep(2.,8.5,mpp));
    float height=hs*(.72+.54*group);
    float limit=height/(.49+.18*cliff);
    float zone=1.-smoothstep(.72,1.19,depth/limit);
    if(zone<=0.)return 0.;

    // Integrate dt/dx = 1/sqrt(g*depth) up a locally straight beach.
    // The small depth offset bounds the wavenumber in the swash.
    float u=depth+.12;
    const float omega=1.94; // dominant swell period of about 3.2 s
    float phase=omega*(t+2.*sqrt(u/9.81)/slope)+4.*group+2.6*stagger;
    float front=fract(phase*(1./6.2831853));
    float cycles=mpp*omega*inversesqrt(9.81*u)*(1./6.2831853);
    float lead=smoothstep(.87,1.,front);
    float trail=1.-smoothstep(0.,.39,front);
    float bore=mix(max(lead,trail),.26,smoothstep(.10,.48,cycles));
    float runup=height*mix(.57,1.12,cliff)*(.81+.44*bore);
    float wash=1.-smoothstep(0.,runup,max(depth,.072*d));
    float cover=clamp(height/(max(mpp,.001)*slope),0.,1.);
    float beat=wave*zone*cover*smoothstep(.12,.79,.55*group+.45*stagger);
    float roller=bore*(1.-.71*cliff);
    float froth=beat*max(roller,wash*(.24+.62*bore));
    if(froth<.002)return 0.;
    float lace=foamLace(p,mpp,vec2(-t*.22,t*.14));
    thick=smoothstep(.24,.89,froth+.27*(lace-.5));
    return min(.86,froth*(.38+.81*lace));
}

// Gravity-wave crests carry an active core and a weaker fringe of bubbles.
float seaWhitecaps(vec2 uvWind,WaterSite site,float depth,float windSpeed,float seaGain,
                   float breaker,float mpp,out float capThick) {
    capThick=0.;
    float capAA=1.-smoothstep(2.8,10.5,mpp);
    if(capAA<=0.||breaker<1.67||depth<3.2)return 0.;
    float breakEnv=smoothstep(.58,1.20,seaGain)*smoothstep(.34,.75,site.reach)
                  *smoothstep(3.0,5.4,windSpeed*site.wind)*smoothstep(3.2,8.5,depth);
    if(breakEnv<=.01)return 0.;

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
    // A translucent fringe keeps the edges of isolated whitecaps soft.
    float stageB=smoothstep(.26,.76,lace+.42*skirtShape-.16)*skirtShape*.54;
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
    // A pinhole pixel subtends axial^3 times the central solid angle.
    // Use the area-equivalent side before projection onto the water.
    float side=footprint*axial*sqrt(axial);
    float sunlight=waterLight(occlusion,cell,level,ray,side);
    float mpp=footprint*inversesqrt(max(.18,-ray.z));
    WaterSite site=basinAt(cell);
    float span=side/max(.005,-ray.z);
    float convergence,hs;
    vec4 gain=waveGain(cell,site,true,span,convergence,hs);
    float seaGain=.35*gain.x+.50*gain.y+.35*gain.z;
    float langGain=.5*(gain.y+gain.z);
    // Resolve wave geometry against the projected pixel area. Keep the
    // original cross-ray footprint for the glint kernel and bed filtering.
    float waveFootprint=side*inversesqrt(max(.025,-ray.z));
    Ripples ripple=ripples(p.xy,waveFootprint,gain);
    ripple.mpp=mpp;
    vec3 n=normalize(vec3(-ripple.slope,1.));
    float sigma2=ripple.unresolved;
    float nv=clamp(dot(n,-ray),0.,1.);
    vec3 reflected=reflect(ray,n);
    float halfPixel=.5*footprint*dot(lens.forward.xyz,ray)/max(.001,length(p));
    float specular=sunlight>0.?sunReflection(n,-ray,nv,ripple,reflected,halfPixel):0.;
    reflected.z=abs(reflected.z);
    float share=options.w*(1.-smoothstep(.75,4.+footprint,abs(level-options.z)));
    float virtualDepth=length(p);
    vec2 spread=projectedSlopes(ray,ripple);
    // Evaluate the fallback sky only for rays missing some of their
    // reflected radiance. Most tiles see a single plane entirely
    // inside the overscanned mirror.
    float coverage=0.;
    vec3 skyReturn=vec3(0.);
    if(share>0.)skyReturn=sampleReflection(ray,reflected,spread,coverage,virtualDepth);
    if(share*coverage<1.)skyReturn=mix(skyAt(reflected),skyReturn,share*coverage);
    float terrainShadow=cloudLight(p.xy,level)*sunlight*planeShade(aircraftMap,p,n);
    vec3 beam=direct.rgb*terrainShadow;
    float f=facetFresnel(nv,spread);
    float viewSky=textureLod(climate,gridUv(grid,cell),0.).b;
    vec3 skyFlux=cloudAmbient(p.xy,level)*mix(.12,1.,viewSky);
    float directShare;
    vec3 incoming=waterIrradiance(skyFlux,beam,directShare);
    float marine=marineFraction(cell,level);
    vec2 mass=waterMass(cell,level,marine);
    vec3 body=waterColumn(cell,mass,site,nv,incoming,ray,n,mpp,sigma2,gain.yz,directShare);

    // Only the marine part of a basin supports persistent bubble foam.
    // The survey places several inland waters on the zero plane too.
    float depth=depthAt(site);
    float windSpeed=length(breeze.xy);
    float foam=0.,thick=0.;
    if(windSpeed>.05&&(depth<3.1*hs||(site.reach>.34&&mpp<12.))) {
        vec2 wpos=cell*grid.eye.w;
        float surfThick=0.,capThick=0.;
        float surfFoam=shoreSurf(wpos,site,depth,marine*hs,mpp,surfThick);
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
