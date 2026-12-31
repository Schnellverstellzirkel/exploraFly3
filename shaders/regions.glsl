#include "grass.glsl"
#ifdef MIRRORED
layout(binding=19) uniform sampler2DArray regionalCover;
#else
layout(binding=23) uniform sampler2DArray regionalCover;
#endif

// 2048² sample centres are at 0.5, 2.5, ... in elevation-grid coordinates.
// The half-cell offset keeps measured cover registered over atlas changes.
vec2 regionalSample(int region,vec2 xy) {
    vec2 uv=fract((xy+5.)*(1./40960.));
    return textureLod(regionalCover,vec3(uv,float(region-SKYE)),0.).rg;
}

// The compensated white rough-diffuse lobe multiplies measured reflectance.
// Integrate the projected tangent correlation once over the incoming
// hemisphere, then return missing energy symmetrically in both directions.
// See research/regions/rough-fit.py for a numerical white-furnace test.
float regionalDeficit(float u){
    return u*(.32243595+u*(.11039358-u*(.10234859+.04173122*u)));
}
float regionalDiffuse(vec3 n,vec3 V,float roughness){
    float l=max(0.,dot(n,sun.xyz));
    float v=max(0.,dot(n,V));
    float s=dot(V,sun.xyz)-l*v;
    float phase=s>0.?s/max(1.e-4,max(l,v)):s;
    const float peak=.28779341;
    const float inverseMean=1./(peak-.07248821);
    phase+=regionalDeficit(l)*regionalDeficit(v)*inverseMean;
    return (1.+roughness*phase)/(1.+roughness*peak);
}

// Aperiodic integer hashes and C2 analytic-derivative gradient noise.
// Exact integer cell indexing preserves uniform precision across the 40 km map
// and completely eliminates periodic tile/mosaic repetition at every altitude.
vec2 desertHash2(ivec2 cell){
    uvec2 q=uvec2(cell)*uvec2(1597334677u,3812015801u);
    q^=q.yx>>15u;
    q*=uvec2(2246822519u,3266489917u);
    q^=q.yx>>13u;
    return vec2(q&65535u)*(2./65535.)-1.;
}

float desertHash1(ivec2 cell){
    uint h=uint(cell.x)*374761393u+uint(cell.y)*668265263u;
    h=(h^(h>>13u))*1274126177u;
    return float((h^(h>>16u))&65535u)*(1./65535.);
}

// Fast aperiodic scalar value noise in [-1, 1] (~1/3 the ALU of desertNoiseD
// when analytic gradients are not needed, e.g. biome masks & reflection passes).
float desertVal(vec2 p){
    vec2 pi=floor(p);
    vec2 f=p-pi;
    ivec2 i=ivec2(pi);
    vec2 u=f*f*(3.-2.*f);
    float a=desertHash1(i);
    float b=desertHash1(i+ivec2(1,0));
    float c=desertHash1(i+ivec2(0,1));
    float d=desertHash1(i+ivec2(1,1));
    return mix(mix(a,b,u.x),mix(c,d,u.x),u.y)*2.-1.;
}

// Returns (value, d/dx, d/dy) with quintic C2 interpolation (no grid creases).
vec3 desertNoiseD(vec2 p){
    vec2 pi=floor(p);
    vec2 f=p-pi;
    ivec2 i=ivec2(pi);
    vec2 u=f*f*f*(f*(f*6.-15.)+10.);
    vec2 du=30.*f*f*(f*(f-2.)+1.);
    vec2 ga=desertHash2(i);
    vec2 gb=desertHash2(i+ivec2(1,0));
    vec2 gc=desertHash2(i+ivec2(0,1));
    vec2 gd=desertHash2(i+ivec2(1,1));
    float va=dot(ga,f);
    float vb=dot(gb,f-vec2(1.,0.));
    float vc=dot(gc,f-vec2(0.,1.));
    float vd=dot(gd,f-vec2(1.,1.));
    float k1=vb-va,k2=vc-va,k3=va-vb-vc+vd;
    float v=va+k1*u.x+k2*u.y+k3*u.x*u.y;
    vec2 g=ga+u.x*(gb-ga)+u.y*(gc-ga)+u.x*u.y*(ga-gb-gc+gd)
          +du*vec2(k1+k3*u.y,k2+k3*u.x);
    return vec3(v,g);
}

// Band-limited asymmetric aeolian ripple wave returning (height, dh/ds).
// Phase reduction keeps trig arguments inside [0, 2*pi] across the 40 km map.
vec2 desertWave(float s,float asym){
    float ph=(s-floor(s))*6.283185307;
    float s1=sin(ph),c1=cos(ph);
    float ph2=ph+ph;
    float s2=sin(ph2),c2=cos(ph2);
    return vec2(s1+asym*s2,6.283185307*(c1+2.*asym*c2));
}

// Smooth analytic MTF low-pass attenuation for an octave of wavelength lambda.
// Eliminates popping and Mach-speed shimmering while preserving crisp detail.
float desertBand(float wavelength,float fp){
    float r=fp/max(.001,wavelength);
    return exp2(-4.6*r*r);
}

// Warped Voronoi polygon crack distance and gradient for dry clay playa pans.
// Returns (edgeFactor in [0=crack,1=plate], plateSlope.x, plateSlope.y, cellRand).
vec4 desertClayPlates(vec2 p){
    vec2 pi=floor(p);
    vec2 f=p-pi;
    ivec2 base=ivec2(pi);
    vec2 r1=vec2(0.),r2=vec2(0.);
    float d1=9.,d2=9.,id=0.;
    for(int y=-1;y<=1;++y){
        for(int x=-1;x<=1;++x){
            ivec2 o=ivec2(x,y);
            vec2 h=desertHash2(base+o)*.38+.5;
            vec2 r=vec2(o)+h-f;
            float d=dot(r,r);
            if(d<d1){
                d2=d1;r2=r1;
                d1=d;r1=r;
                id=desertHash1(base+o);
            }else if(d<d2){
                d2=d;r2=r;
            }
        }
    }
    vec2 edgeDir=r2-r1;
    float edgeLen=max(1.e-4,length(edgeDir));
    edgeDir/=edgeLen;
    float edgeDist=dot(.5*(r1+r2),edgeDir);
    float crack=smoothstep(.025,.14,edgeDist);
    // Subtle upturned desiccation curl near polygon rims.
    float rimCurl=(1.-smoothstep(.06,.30,edgeDist))*crack;
    vec2 plateSlope=edgeDir*(rimCurl*.32)-r1*.12;
    return vec4(crack,plateSlope,id);
}

Geology regionalSand(vec3 p,vec3 macro,vec3 V,float footprint,vec2 survey,out vec2 gain){
    vec2 rb=survey*(255./256.)*vec2(.625,.3125);
    float green=dot(rb,vec2(.3559264,.9201833))-.00649912;
    vec3 surface=max(vec3(.006),vec3(rb.x,green,rb.y));
    float sand=1.-smoothstep(.20,.39,rb.y/max(.01,rb.x));
    vec3 n=macro;
    float extraVar=0.;
    float sparkFade=0.;
    vec3 sparkDir=macro;
    float varnish=0.;
    float slipMask=0.;
    if(footprint<160.){
        vec2 xy=mod(p.xy,40960.)-20480.;
        // Effective isotropic footprint on the tangent plane, conservative at grazing angles.
        float nv=max(.08,dot(macro,V));
        float fp=footprint*min(2.8,max(1.,.55/nv));
        // Long-term SSW transport frame (anchored in ground, never rotates with gusts).
        const vec2 down=vec2(.38268343,.92387953);
        const vec2 across=vec2(-.92387953,.38268343);
        // Incommensurate rotations prevent any two scales from sharing an axis.
        const mat2 rotA=mat2(.80,.60,-.60,.80);
        const mat2 rotB=mat2(.42261826,.90630779,-.90630779,.42261826);
        const mat2 rotC=mat2(-.73135370,.68199836,-.68199836,-.73135370);
        vec2 st=vec2(dot(xy,down),dot(xy,across));
        vec2 slope=vec2(0.);
        float stable=smoothstep(.83,.95,macro.z);
        float windProj=dot(macro.xy,down);
        float windward=smoothstep(-.12,.26,-windProj);
        float leeward=smoothstep(.04,.32,windProj);
        // Scale A: Broad aperiodic aeolian swells & apron undulations (380 m & 145 m).
        float bA1=desertBand(380.,fp);
        vec2 qA1=vec2(st.x/380.,st.y/820.);
        vec3 nA1=desertNoiseD(qA1);
        vec2 gA1=vec2(nA1.y/380.,nA1.z/820.);
        slope+=(gA1.x*down+gA1.y*across)*(12.0*bA1*sand*stable);
        extraVar+=(1.-bA1)*.008*sand;
        float patchMask=1.;
        float bA2=desertBand(145.,fp);
        if(bA2>.01){
            vec2 qA2=(rotA*(st+vec2(47.,-93.)))/145.;
            vec3 nA2=desertNoiseD(qA2);
            vec2 gA2=(transpose(rotA)*nA2.yz)/145.;
            slope+=(gA2.x*down+gA2.y*across)*(5.5*bA2*sand*(.45+.55*stable));
            // Subtle natural ferric-oxide vs paler quartz sorting along swells.
            surface*=1.+(.042*nA1.x+.028*nA2.x)*bA2*sand;
            patchMask=.38+.62*smoothstep(-.40,.45,nA2.x+.4*nA1.x);
            extraVar+=(1.-bA2)*.010*sand;
        }
#ifndef MIRRORED
        // Scale B: Warped secondary megaripples (32 m & 11.5 m) with organic bifurcations.
        // Strictly translation-invariant phase (never multiply macro slope by world coords).
        if(fp<42.){
            float bB1=desertBand(32.,fp);
            float bB2=desertBand(11.5,fp);
            vec2 wCoords=rotB*(st*(1./86.)+vec2(3.1,-1.7));
            vec3 warpB=desertNoiseD(wCoords);
            vec2 warpGrad=(transpose(rotB)*warpB.yz)*(1./86.);
            if(sand>.01){
                float s1=st.x*(1./32.)+.75*warpB.x;
                vec2 gs1=vec2(1./32.,0.)+.75*warpGrad;
                vec2 w1=desertWave(s1,.18);
                float amp1=.11*bB1*sand*stable*(.28+.72*windward)*patchMask;
                vec2 d1=gs1*(w1.y*amp1);
                slope+=d1.x*down+d1.y*across;
                extraVar+=(1.-bB1)*.010*sand*windward;
                if(bB2>.01){
                    vec2 qB2=rotC*(st*(1./11.5)+vec2(-5.3,2.9));
                    vec3 wB2n=desertNoiseD(qB2*.35);
                    float s2=(st.x*.94+st.y*.34)*(1./11.5)+.68*wB2n.x;
                    vec2 gs2=vec2(.94,.34)*(1./11.5)
                            +(transpose(rotC)*wB2n.yz)*(.68*.35/11.5);
                    vec2 w2=desertWave(s2,.20);
                    float amp2=.052*bB2*sand*stable*(.22+.78*windward)*patchMask;
                    vec2 d2=gs2*(w2.y*amp2);
                    slope+=d2.x*down+d2.y*across;
                    extraVar+=(1.-bB2)*.012*sand*windward;
                }
                // Scale C: Slip-face grain-flow avalanche lobes on steep leeward faces.
                float steep=1.-smoothstep(.82,.96,macro.z);
                slipMask=steep*leeward*sand;
                if(slipMask>.01){
                    float slopeLen=max(.01,length(macro.xy));
                    vec2 fall=macro.xy/slopeLen;
                    vec2 acrossFall=vec2(-fall.y,fall.x);
                    vec2 uvSlip=vec2(dot(xy,acrossFall)/9.5,dot(xy,fall)/34.);
                    vec3 sl=desertNoiseD(uvSlip+vec2(1.9,warpB.x*.6));
                    float lobe=smoothstep(.08,.55,abs(sl.x));
                    float signL=sl.x>=0.?1.:-1.;
                    float bSlip=desertBand(10.,fp);
                    vec2 gSlip=(acrossFall*(sl.y/9.5)+fall*(sl.z/34.))*(signL*.72*bSlip*slipMask);
                    slope+=gSlip;
                    // Freshly sheared avalanche lobes are slightly darker/warmer.
                    surface*=1.-.068*(1.-lobe)*bSlip*slipMask;
                }
            }
            // Scale D: Close-range wind ripples (2.8 m, 0.92 m, 0.28 m) at 20-150 m AGL.
            if(fp<3.8 && sand>.01){
                float bR1=desertBand(2.8,fp);
                float bR2=desertBand(.92,fp);
                float bR3=desertBand(.28,fp);
                vec3 rWarp=desertNoiseD(rotA*(st*(1./11.5)+vec2(7.3,-4.1)));
                vec2 rWarpG=(transpose(rotA)*rWarp.yz)*(1./11.5);
                float ripplePatch=.42+.58*smoothstep(-.45,.50,rWarp.x+.35*warpB.x);
                float rippleMask=sand*(.18+.82*stable)*(.30+.70*windward)*(1.-.68*slipMask)*ripplePatch;
                // Primary metre-scale bifurcating ripples.
                float sr1=(st.x*.985-st.y*.17)*(1./2.8)+.72*rWarp.x;
                vec2 gsr1=vec2(.985,-.17)*(1./2.8)+.72*rWarpG;
                vec2 wr1=desertWave(sr1,.22);
                vec2 dr1=gsr1*(wr1.y*.044*bR1*rippleMask);
                // Secondary decimetre ripples (offset crossing wind angle for Y-junctions).
                vec2 dr2=vec2(0.);
                if(bR2>.01){
                    float sr2=(st.x*.94+st.y*.34)*(1./.92)+.55*rWarp.x;
                    vec2 gsr2=vec2(.94,.34)*(1./.92)+.55*rWarpG;
                    vec2 wr2=desertWave(sr2,.24);
                    dr2=gsr2*(wr2.y*.015*bR2*rippleMask);
                }
                // Fine impact ripples (visible below ~50 m AGL, smoothly vanished past Nyquist).
                vec2 dr3=vec2(0.);
                if(bR3>.01){
                    float sr3=st.x*(1./.28)+.42*rWarp.x;
                    vec2 gsr3=vec2(1./.28,0.)+.42*rWarpG;
                    vec2 wr3=desertWave(sr3,.22);
                    dr3=gsr3*(wr3.y*.005*bR3*rippleMask);
                }
                vec2 dRip=dr1+dr2+dr3;
                slope+=dRip.x*down+dRip.y*across;
                // Subtle sunlit crest brightening vs trough dust shading.
                surface*=1.+.024*wr1.x*bR1*rippleMask;
                extraVar+=(1.-bR1)*.010*rippleMask+(1.-bR2)*.014*rippleMask+(1.-bR3)*.012*rippleMask;
                // World-anchored quartz grain orientation for shimmer-free micro-glints.
                vec3 sparkN=desertNoiseD(rotB*(xy*1.9));
                sparkFade=sand*(1.-smoothstep(.15,2.2,fp));
                vec3 sg=vec3(transpose(rotB)*sparkN.yz*.26,0.);
                sparkDir=normalize(macro+sg-macro*dot(macro,sg));
            }
            // Scale E: Dry clay playa pan desiccation cracks & varnished desert pavement scree.
            if(sand<.99 && fp<8.5){
                float expo=1.-sand;
                float bPan=desertBand(3.6,fp);
                float panFrac=smoothstep(.26,.46,rb.y/max(.01,rb.x));
                vec3 panWarp=desertNoiseD(xy*(1./5.8));
                vec2 panCoord=(xy+panWarp.yz*1.35)*(1./2.9);
                vec4 plate=desertClayPlates(panCoord);
                vec2 plateGrad=plate.yz*(bPan*panFrac*expo*.42);
                // Cracks darken the pale clay crust noticeably.
                surface*=mix(1.,mix(.62,.97+.08*plate.w,plate.x),bPan*panFrac*expo);
                slope+=plateGrad;
                // Scattered desert-pavement gravel / angular scree with manganese varnish.
                float bScree=desertBand(1.3,fp);
                float bPebble=desertBand(.36,fp);
                vec3 sc1=desertNoiseD(rotA*(xy*(1./1.45)));
                vec2 sc1g=(transpose(rotA)*sc1.yz)*(1./1.45);
                vec3 sc2=desertNoiseD(rotC*(xy*(1./.42)));
                vec2 sc2g=(transpose(rotC)*sc2.yz)*(1./.42);
                float clast=smoothstep(.08,.52,sc1.x*.65+sc2.x*.35);
                float screeMask=expo*(1.-.65*panFrac);
                slope+=(sc1g*.55*bScree+sc2g*.22*bPebble)*screeMask;
                surface*=mix(1.,.74+.36*(1.-clast),screeMask*(.65*bScree+.25*bPebble));
                varnish=clast*screeMask;
                extraVar+=(1.-bScree)*.015*screeMask;
            }
        }
#endif
        vec3 g=vec3(slope,0.);
        n=normalize(macro+g-macro*dot(macro,g));
    }
    // #47 Intertidal wet beach/rock splash collar along the Atlantic coast.
    float coastWet=0.;
    if(p.z<2.4) {
        vec2 xy=mod(p.xy,40960.)-20480.;
        float bTide=desertBand(4.0,footprint);
        float tN=desertVal(xy*(1./18.)+vec2(3.1,-4.2));
        float splashTop=clamp(mix(1.15,2.0,1.-smoothstep(.60,.96,macro.z))+.32*tN*bTide,.55,2.4);
        coastWet=1.-smoothstep(.22,splashTop,p.z);
        surface*=mix(vec3(1.),vec3(.53,.55,.58),coastWet);
    }
    float rough=mix(.56,.76,sand);
    gain=vec2(regionalDiffuse(n,V,rough),1.);
    // Differentiated desert reflectivity:
    // - Dry aeolian sand: warm dielectric F0=0.026, matte-rough base + delicate quartz sparkle.
    //   Prevents plastic/silky horizon sheen at km scale under low grazing sun.
    // - Fresh leeward slip-face sand: slightly smoother well-sorted sheen.
    // - Varnished desert pavement / scree: higher F0=0.048, noticeably glossier coat.
    // - Pale dry clay pan: matte diffuse, low F0=0.022, high roughness.
    float clay=(1.-sand)*(1.-varnish);
    float F0=mix(mix(.022,.048,varnish),.026,sand);
    float baseAlpha=mix(mix(.82,.30,varnish),mix(.68,.58,slipMask),sand);
    F0=mix(F0,.020,coastWet);
    baseAlpha=mix(baseAlpha,.14,coastWet);
    float alpha=sqrt(baseAlpha*baseAlpha+extraVar*(1.-coastWet));
    float glintW=mix(mix(.07*varnish,.09*sparkFade,sand)*(1.-.85*clay),.14,coastWet);
    float gAlpha=mix(mix(.095,.088,sand),.06,coastWet);
    float specular=geologySurfaceShine(n,V,sun.xyz,sparkDir,footprint,F0,alpha,glintW,gAlpha)
                  *mix(.22,1.,max(max(sand,varnish),coastWet));
    return Geology(clamp(surface,vec3(.006),vec3(.96)),n,0.,0.,specular);
}

vec3 regionalWall(vec2 p,float layer,float lod,int axis){
    const vec3 neutral=vec3(128.,128.,96.)/255.;
#ifdef MIRRORED
    vec3 wall=textureLod(grassScan,vec3(p,layer),lod).rgb;
#else
    // Two staggered views of the same outcrop. The crossover is slanted
    // so the boundaries cannot coincide with the vertical periodicity.
    float position=dot(p,vec2(.73,1.07));
    int i=int(floor(position));
    float t=smoothstep(.04,.96,fract(position));
    vec2 w=normalize(vec2(1.-t,t));
    vec2 a=shift(ivec2(i,axis)),b=shift(ivec2(i+1,axis));
    vec3 x=textureLod(grassScan,vec3(p+a,layer),lod).rgb;
    vec3 y=textureLod(grassScan,vec3(p+b,layer),lod).rgb;
    vec3 wall=neutral+(x-neutral)*w.x+(y-neutral)*w.y;
#endif
    return (wall*255.-vec3(128.,128.,0.))*vec3(4./128.,4./128.,1./96.);
}

Geology regionalCanyon(vec3 p,vec3 macro,vec3 V,float footprint,vec2 survey,out vec2 gain){
    vec2 rb=survey*(255./256.)*vec2(.5,.25);
    float dark=max(0.,.20-rb.x);
    float green=dot(rb,vec2(.38365777,.80772391))-.00842866
               +dark*(.07745606+1.03960321*dark);
    vec3 surface=max(vec3(.006),vec3(rb.x,green,rb.y));
    vec2 xy=mod(p.xy,40960.)-20480.;
    vec3 n=macro;
    float cliff=1.-smoothstep(.48,.91,macro.z);
    if(footprint<48.) {
        Rock r=sampleRock(vec3(xy,p.z),macro,92.,footprint,false);
        float weight=1.-smoothstep(24.,48.,footprint);
        vec3 g=r.slope*mix(.5,1.1,cliff)*weight;
        if(cliff>0.){
            float layer=float(textureSize(grassScan,0).z-1);
            // This channel is in island coordinates. The other three hold
            // periodic wall relief and diffuse visibility in surface metres.
            vec2 uv=fract((p.xy+5.)*(1./40960.));
            float cap=textureLod(grassScan,vec3(uv,layer),0.).a*1020.;
            float depth=cap-p.z;
            float bed=p.z-dot(xy,vec2(.004,-.012));
            float lod=log2(max(.01,6.4*footprint));
            vec2 w=macro.xy*macro.xy;
            w*=w;
            w/=w.x+w.y;
            vec2 st=xy*(1./256.);
            vec3 west=regionalWall(vec2(st.y,bed*(1./80.)),layer,lod,5);
            vec3 north=regionalWall(vec2(st.x,bed*(1./80.)),layer,lod,9);
            float brightness=max(.12,dot(w,vec2(west.b,north.b)));
            vec3 wall=vec3(0.,west.rg)*w.x+vec3(north.r,0.,north.g)*w.y;
            float amount=cliff*weight;
            g+=wall*(amount/brightness);
            // A vertical face occupies a vanishing fraction of a nadir
            // sensor pixel. Use a geological prior for that missing area.
            // Endmembers measured on gently sloping exposed beds.
            const vec3 iron=vec3(.228543,.114362,.045298);
            const vec3 pale=vec3(.333304,.235502,.147178);
            float width=max(2.,footprint);
            float bleach=smoothstep(.22,.40,rb.y/max(.01,rb.x));
            float boundary=8.-.0004*xy.x;
            float top=1.-smoothstep(boundary-width,boundary+width,depth);
            float confidence=smoothstep(-16.,-4.,depth)*(1.-smoothstep(120.,160.,depth));
            vec3 prior=mix(iron,pale,top*bleach);
            surface=mix(surface,prior,(1.-macro.z)*amount*confidence);
            surface*=mix(1.,brightness*.92852,amount);
        }
#ifndef MIRRORED
        if(footprint<1.8){
            float bG=desertBand(.9,footprint);
            vec3 grain=desertNoiseD(xy*(1./1.4));
            g+=vec3(grain.yz*.26*bG,0.);
        }
#endif
        surface*=mix(1.,clamp(r.ratio,.27,2.),(.45+.55*cliff)*weight);
        n=normalize(macro+g-macro*dot(macro,g));
    }
    gain=vec2(regionalDiffuse(n,V,.6),1.);
    // Desert sandstone plateau (matte) vs varnished canyon cliff walls.
    float F0=mix(.032,.043,cliff);
    float alpha=mix(.64,.38,cliff);
    float specular=geologySurfaceShine(n,V,sun.xyz,n,footprint,F0,alpha,.07*cliff,.085);
    return Geology(surface,n,0.,0.,specular);
}

// Avoid lattice repetition on open glacial plains. A single projection
// suffices where the fourth-power side weights total less than one percent.
Rock regionalBasalt(vec3 p,vec3 macro,float span,float footprint){
    if(macro.z<.96)return sampleRock(p,macro,span,footprint,true);
    vec4 r=irregular(p.xy/span,log2(max(.01,1024.*footprint/span))-.12);
    vec3 slope=vec3(2.*(r.rg-vec2(130.,127.)/255.),0.);
    float l=max(.01,r.b)*(255./128.);
    return Rock(slope,l*l,r.a);
}

Geology regionalTundra(vec3 p,vec3 macro,vec3 V,float footprint,vec2 survey,out vec2 gain){
    // Late-summer NDSI separates ablation ice from the black outwash.
    // Preserve independent visible brightness across the tributaries.
    float index=(255.*survey.x-128.)/127.;
    float ice=clamp(-index,0.,1.);
    float moss=clamp(index,0.,1.);
    float light=max(.012,survey.y*survey.y);
    float firn=smoothstep(.28,.73,light);
    vec3 stoneColor=vec3(.060,.055,.047);
    vec3 vegetation=vec3(.055,.067,.028);
    vec3 glacier=mix(vec3(.20,.31,.39),vec3(.801,.823,.835),firn);
    vec3 rgb=mix(mix(stoneColor,vegetation,moss),glacier,ice);
    rgb*=light/dot(rgb,vec3(.2126,.7152,.0722));
    vec3 n=macro;
    vec3 sparkDir=macro;
    float dampStone=0.;
    float iceCrev=0.;
    vec2 qxy=p.xy-20480.;
    if(footprint<56.){
        vec3 q=vec3(qxy,p.z);
        Rock rock=regionalBasalt(q,macro,58.,footprint);
        float u=1.-smoothstep(14.,56.,footprint);
        float exposed=1.-.71*ice-.43*moss;
        vec3 g=rock.slope*(u*exposed);
        float ratio=mix(1.,clamp(rock.ratio,.25,2.1),u*exposed);
#ifndef MIRRORED
        // Break up outwash basalt sheen with aperiodic damp gravel patches.
        if(ice<.95 && moss<.95){
            vec3 wetN=desertNoiseD(q.xy*(1./48.));
            dampStone=smoothstep(-.05,.38,wetN.x)*(1.-ice)*(1.-moss);
            rgb*=1.-.12*dampStone;
            if(footprint<2.2){
                float bF=desertBand(.85,footprint);
                vec3 fine=desertNoiseD(q.xy*(1./1.9));
                g+=vec3(fine.yz*.24*bF*exposed,0.);
            }
        }
        if(footprint<.76 && moss>.01){
            float w=moss*(1.-smoothstep(.10,.76,footprint));
            vec4 field=grassField(q.xy/2.5,log2(max(.01,204.8*footprint)),0.);
            float leaf=max(.18,1.+field.b*(255./96.));
            g+=vec3(field.rg*((255./128.)/leaf),0.)*w;
            ratio*=mix(1.,leaf,w);
        }
#endif
        rgb*=ratio;
        n=normalize(macro+g-macro*dot(macro,g));
    }
    // #49 Vatnajokull glacier blue SSS, transverse crevasse striations, sastrugi & moraine dirt.
    if(ice>.05) {
        float ablIce=ice*(1.-firn);
        float backLit=pow(clamp(.5+.5*dot(-V,sun.xyz),0.,1.),2.4);
        float grazeRim=pow(1.-clamp(dot(n,V),0.,1.),2.2);
        float shadowSide=1.-smoothstep(.05,.60,max(0.,dot(n,sun.xyz)));
        // Concentrate glacial cyan-azure SSS on exposed ablation blue-ice, shadowed hollows
        // & backlit grazing rims so bright sunlit firn stays crisp natural white.
        float sssGlow=(.54*ablIce+.10*ice)*(.22+.78*max(backLit*grazeRim,shadowSide*.65+.30*grazeRim));
        rgb=mix(rgb,rgb*vec3(.66,.94,1.08)+vec3(.012,.062,.108)*ablIce,clamp(sssGlow,0.,.62));
        // Transverse crevasse bands across sloping Vatnajokull icefall tongues.
        // Strictly gated off flat ice (macro.z < 0.96) with gentle monotonic warp (zero bullseyes).
        float crevSlope=smoothstep(.45,.72,macro.z)*(1.-smoothstep(.88,.96,macro.z));
        float cBand=desertVal(qxy*(1./185.)+vec2(1.7,-2.9));
        float crevGate=smoothstep(-.16,.38,cBand+.40*(1.-firn))*ice*crevSlope;
        if(crevGate>.02) {
            float bC1=desertBand(7.5,footprint);
            float cWarp=desertVal(qxy*(1./90.)+vec2(-4.3,2.1));
            float zT=(p.z+cWarp*5.5+cBand*7.5)*(1./12.5);
            float f1=abs(fract(zT)-.5);
            float crack1=1.-smoothstep(.025,.16,f1);
            float bC2=desertBand(3.0,footprint);
            float f2=abs(fract(zT*2.41+.31+.22*cWarp)-.5);
            float crack2=(1.-smoothstep(.035,.15,f2))*bC2*.55;
            iceCrev=clamp(((crack1+crack2)*bC1+.15*(1.-bC1))*crevGate,0.,1.);
            rgb=mix(rgb,vec3(.05,.24,.42)*max(.45,light),iceCrev*.82);
#ifndef MIRRORED
            if(bC1>.01) {
                float lipSign=(fract(zT)<.5)?1.:-1.;
                float lipMask=smoothstep(.02,.08,f1)*(1.-smoothstep(.10,.22,f1))*crevGate*bC1;
                vec3 cGrad=vec3(0.,0.,lipSign*.42*lipMask);
                n=normalize(n+(cGrad-macro*dot(macro,cGrad)));
            }
#endif
        }
        // Subtle dirty lateral/ablation moraine debris along glacier margins.
        float margin=smoothstep(.05,.38,ice)*(1.-smoothstep(.45,.92,ice));
        rgb=mix(rgb,vec3(.12,.115,.105)*max(.5,light),margin*.42);
#ifndef MIRRORED
        if(footprint<10.) {
            const vec2 wA=vec2(.76,.649923);
            const vec2 wB=vec2(-.649923,.76);
            vec2 sw=vec2(dot(qxy,wA),dot(qxy,wB));
            float sW=ice*(.45+.55*firn)*smoothstep(.55,.88,macro.z);
            vec2 sSlope=vec2(0.);
            float rShade=0.;
            float bSM=desertBand(9.5,footprint);
            if(bSM>.01) {
                vec3 snM=desertNoiseD(vec2(sw.x*(1./32.),sw.y*(1./9.5)));
                vec2 sgM=wA*(snM.y*(1./32.))+wB*(snM.z*(1./9.5));
                sSlope+=sgM*(.95*bSM)*sW;
                rShade+=snM.x*.034*bSM*sW;
            }
            if(footprint<4.5) {
                float bS1=desertBand(3.6,footprint);
                vec3 sn1=desertNoiseD(vec2(sw.x*(1./13.),sw.y*(1./3.6)));
                vec2 sg1=wA*(sn1.y*(1./13.))+wB*(sn1.z*(1./3.6));
                float bS2=desertBand(1.2,footprint);
                vec2 sg2=vec2(0.);
                float sv2=0.;
                if(bS2>.01) {
                    vec3 sn2=desertNoiseD(vec2(sw.x*(1./4.0)+2.9,sw.y*(1./1.2)-1.7)+sn1.x*.35);
                    sg2=wA*(sn2.y*(1./4.0))+wB*(sn2.z*(1./1.2));
                    sv2=sn2.x;
                }
                vec2 mSlope=(sg1*(.56*bS1)+sg2*(.18*bS2))*sW;
                sSlope+=mSlope;
                rShade+=(sn1.x*.040*bS1+sv2*.020*bS2)*sW;
                if(footprint<1.6) {
                    float bCry=desertBand(.45,footprint);
                    vec3 cN=desertNoiseD(qxy*(1./.55)+vec2(6.1,-9.3));
                    vec3 cSp=vec3(cN.yz*(.32*bCry)+mSlope*1.2,0.);
                    sparkDir=normalize(n+cSp-macro*dot(macro,cSp));
                }
            }
            vec3 sGrad=vec3(sSlope,0.);
            n=normalize(n+(sGrad-macro*dot(macro,sGrad)));
            rgb*=1.+rShade*vec3(1.16,.95,.82);
        }
#endif
    }
    // #47 Intertidal wet-basalt coastal splash zone along Icelandic shores.
    float coastWet=0.;
    if(p.z<2.8 && ice<.5) {
        float bTide=desertBand(4.0,footprint);
        float tN=desertVal(qxy*(1./16.)+vec2(-2.1,4.7));
        float splashTop=clamp(mix(1.30,2.30,1.-smoothstep(.55,.95,macro.z))+.34*tN*bTide,.65,2.7);
        coastWet=(1.-smoothstep(.26,splashTop,p.z))*(1.-.85*moss)*(1.-ice);
        rgb*=mix(vec3(1.),vec3(.52,.54,.57),coastWet);
    }
    gain=vec2(regionalDiffuse(n,V,mix(.68,.27,ice)),1.);
    // Differentiate glossy blue ablation ice, sparkling firn, damp/coastal basalt stone,
    // and velvety matte tundra moss.
    float blueIce=max(ice*(1.-firn),iceCrev*.75);
    float stone=(1.-ice)*(1.-moss);
    float F0=mix(.044,mix(.038,.024,dampStone),stone);
    F0=mix(F0,.024,moss);
    F0=mix(F0,mix(.020,.018,firn),ice);
    F0=mix(F0,.020,coastWet);
    float alpha=mix(.54,mix(.44,.26,dampStone),stone);
    alpha=mix(alpha,.80,moss);
    alpha=mix(alpha,mix(.15,.46,firn),ice);
    alpha=mix(alpha,.14,max(coastWet,iceCrev*.7));
    float glint=mix(.07,.18,max(ice,coastWet*.8))*(1.-moss*(1.-coastWet));
    float gAlpha=mix(.085,.060,max(ice,coastWet));
    float specular=geologySurfaceShine(n,V,sun.xyz,sparkDir,footprint,F0,alpha,glint,gAlpha)
                  *mix(1.,.14,moss*(1.-coastWet));
    return Geology(min(rgb,vec3(.985)),n,ice*firn,moss,specular);
}

Geology regionalGeology(int region,vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,
                         out vec2 response) {
    vec2 spectral=regionalSample(region,p.xy);
    if(region==DUNES)return regionalSand(p,macro,V,footprint,spectral,response);
    if(region==CANYON)return regionalCanyon(p,macro,V,footprint,spectral,response);
    if(region==TUNDRA)return regionalTundra(p,macro,V,footprint,spectral,response);
    vec2 xy=mod(p.xy,40960.)-20480.;
    float index=spectral.x;
    float growth=smoothstep(.57,.93,index);
    float water=smoothstep(-.05,.20,.5-shape.a);
    Pasture meadow=pasture(p,macro,V,footprint,growth,water);
    float grade=smoothstep(.48,.89,macro.z);
    float cover=grade*smoothstep(.25,.68,index);

    // #50 Isle of Skye Scottish Highland biome mosaic:
    // multi-scale aperiodic purple-brown Calluna heather, warm russet-copper bracken,
    // dark wet peat-hag scars, vivid emerald-chartreuse sphagnum flushes, faint contour
    // sheep tracks (terracettes), and weathered basalt/gabbro scree outcrops.
    const mat2 skyeRotA=mat2(.80,.60,-.60,.80);
    const mat2 skyeRotB=mat2(.42261826,.90630779,-.90630779,.42261826);
    float bMeso=desertBand(28.,footprint);
    float bDetail=desertBand(8.0,footprint);
    float nBroad=desertVal(xy*(1./145.)+vec2(2.3,-1.7));
    float nMeso=desertVal(skyeRotA*(xy*(1./36.)+vec2(-4.1,6.3))+vec2(nBroad,-nBroad)*.42);
    float nFine=bDetail>.01?desertVal(skyeRotB*(xy*(1./9.2)+vec2(8.7,-3.2))+vec2(nMeso,-nMeso)*.32):0.;
    float ecoPatch=.52*nBroad+.33*nMeso*bMeso+.15*nFine*bDetail;

    // Weathered basalt/gabbro outcrops & rock ribs poking through convex ridge shoulders.
    float convexKnoll=smoothstep(.49,.61,shape.a);
    float steepShoulder=1.-smoothstep(.70,.93,macro.z);
    float outcropMask=convexKnoll*steepShoulder
                     *smoothstep(.04,.44,nMeso*.62+nBroad*.38+.20*nFine*bDetail);
    // Coastal salt spray thins moor turf down to bare wet rock along sea cliffs & beaches.
    float coastThin=smoothstep(.55,2.2,p.z-.35*nFine*bDetail);
    cover=clamp(cover*(1.-.78*outcropMask)*coastThin,0.,1.);

    response=mix(vec2(1.),vec2(meadow.direct,meadow.sky),cover);
    vec3 n=meadow.normal;
    float specScale=spectral.y*(255./128.);
    vec3 color=meadow.albedo*specScale;

    float moorWet=0.;
    if(cover>.005) {
        vec3 baseTint=meadow.ratio*specScale;
        // (a) Deep purple-brown Calluna heather on drier convex knolls & ridge crests.
        float dryConvex=smoothstep(.47,.59,shape.a)*(1.-.85*water);
        float heatherPatch=smoothstep(-.10,.34,ecoPatch+.18*nBroad)*(.38+.62*dryConvex)
                          *smoothstep(22.,120.,p.z);
        vec3 heatherCol=mix(vec3(.052,.030,.033),vec3(.070,.038,.042),
                            smoothstep(-.35,.45,nMeso*.7+.3*nFine*bDetail))*baseTint;

        // (b) Warm russet-copper bracken & golden Molinia bands on sheltered mid-slopes.
        float midSlope=smoothstep(18.,72.,p.z)*(1.-smoothstep(275.,435.,p.z))
                      *smoothstep(.58,.77,macro.z)*(1.-smoothstep(.91,.985,macro.z));
        float brackenPatch=smoothstep(-.08,.36,-nBroad*.62+nMeso*.56+.18*nFine*bDetail)
                          *midSlope*(1.-.70*water);
        vec3 brackenCol=mix(vec3(.092,.050,.016),vec3(.083,.063,.019),
                            smoothstep(-.3,.4,nMeso))*baseTint;

        // (c) Dark wet peat hags & eroded dark-umber bog-soil scars on high plateau breaks.
        // Ragged FBM eroded patches (never closed contour rings).
        float plateauBench=smoothstep(95.,215.,p.z)*smoothstep(.77,.93,macro.z);
        float bogPocket=smoothstep(-.05,.38,nBroad+.22*(.52-shape.a));
        float peatFbm=.54*nMeso+.46*nFine*bDetail;
        float peatScar=smoothstep(.26,.52,peatFbm)*bogPocket*plateauBench;
        float peatMask=clamp(peatScar*mix(.45,1.,bMeso),0.,1.);
        vec3 peatCol=vec3(.018,.014,.011)*baseTint;

        // (d) Vivid mossy emerald-chartreuse wet sphagnum & rush drainage flushes along concave gullies.
        float gullyFlush=smoothstep(.052,.25,.50-shape.a)*(1.-smoothstep(.62,.88,1.-macro.z));
        float flushVar=.42+.58*smoothstep(-.22,.44,nMeso*.55+nFine*.45*bDetail);
        float flushMask=clamp(gullyFlush*flushVar,0.,1.);
        vec3 flushCol=mix(vec3(.036,.074,.015),vec3(.050,.088,.017),
                          smoothstep(-.3,.45,nMeso))*baseTint;

        color=mix(color,heatherCol,heatherPatch*.80);
        color=mix(color,brackenCol,brackenPatch*.72);
        color=mix(color,flushCol,flushMask*.76);
        color=mix(color,peatCol,peatMask*.86);
        // Subtle meso-scale windswept moorland mottling (zero-mean breakup on uniform hills).
        color*=1.+.09*nFine*bDetail;
        moorWet=max(flushMask*.48*water,peatMask*.58);

#ifndef MIRRORED
        if(footprint<6.0) {
            vec2 ecoSlope=vec2(0.);
            // Woody heather, bracken & peat tussock micro-relief.
            float bHumm=desertBand(2.4,footprint);
            vec3 hN=desertNoiseD(skyeRotA*(xy*(1./2.6)));
            vec2 hGrad=(transpose(skyeRotA)*hN.yz)*(1./2.6);
            ecoSlope+=hGrad*(.32*bHumm*(.22+heatherPatch*.65+brackenPatch*.45+peatMask*.75));

            // Delicate faint contour-following sheep tracks (terracettes) on grazing mid-slopes.
            float bTrack=desertBand(1.4,footprint);
            float trackZone=smoothstep(.58,.74,macro.z)*(1.-smoothstep(.88,.96,macro.z))
                           *smoothstep(18.,55.,p.z)*(1.-smoothstep(340.,480.,p.z))
                           *(1.-peatMask)*(1.-.65*flushMask);
            if(bTrack>.01 && trackZone>.02) {
                float contourWarp=2.2*nMeso+.85*nFine;
                float terr=(p.z+contourWarp)*(1./3.3);
                float td=abs(fract(terr)-.5);
                float trackGate=smoothstep(-.15,.38,nBroad*.5-nMeso*.65+.18);
                float track=(1.-smoothstep(.02,.11,td))*trackZone*trackGate*bTrack;
                color=mix(color,color*vec3(1.18,1.08,.90)+vec3(.006,.005,.003),track*.42);
                float side=(fract(terr)<.5)?1.:-1.;
                vec2 fallDir=macro.xy*inversesqrt(max(1.e-4,dot(macro.xy,macro.xy)));
                ecoSlope+=fallDir*(side*.18*track);
            }
            vec3 eg=vec3(ecoSlope,0.);
            n=normalize(n+eg-macro*dot(macro,eg));
        }
#endif
    }

    if(cover<1.) {
        // Successive flood basalts, 24 flows over ~300 m, dip west.
        // Bedding, weathered seams and gravity all remain in island metres.
        float bed=p.z-.04*xy.x;
        Rock mineral=regionalBasalt(vec3(xy,bed*.52),macro,74.,footprint);
        vec3 g=mineral.slope*vec3(1.3,1.3,.68);
        float thickness=12.5;
        float age=bed/thickness+mineral.relief-.5;
        float cracks=abs(fract(age)-.5);
        float strata=(.22-smoothstep(.035,.18,cracks)*.22)*(1.-smoothstep(.8,5.,footprint));
        vec3 rock=mix(vec3(.045,.044,.040),vec3(.074,.067,.053),mineral.relief);
        rock*=clamp(mineral.ratio,.18,2.4)*(1.-strata)*(1.-.24*water);
#ifndef MIRRORED
        // Weathered basalt/gabbro angular scree clasts on crag aprons & rocky outcrops.
        if(footprint<4.2) {
            float bScree=desertBand(1.4,footprint);
            vec3 scN=desertNoiseD(skyeRotB*(xy*(1./1.8)));
            vec2 scG=(transpose(skyeRotB)*scN.yz)*(1./1.8);
            float screeWeight=(1.-cover)*bScree;
            g+=vec3(scG*.42*screeWeight,0.);
            rock*=1.+.16*scN.x*screeWeight;
        }
#endif
        vec3 rockN=normalize(macro+g-macro*dot(macro,g));
        n=normalize(mix(rockN,n,cover));
        color=mix(rock,color,cover);
    }

    // #47 Intertidal wet-rock coastal splash zone on Skye headlands & sea cliffs (0..~2.5 m).
    float coastWet=0.;
    if(p.z<3.0) {
        float rockExp=1.-smoothstep(.55,.95,macro.z);
        float bTide=desertBand(4.0,footprint);
        float tN=desertVal(xy*(1./16.)+vec2(5.1,-2.7));
        float tideVar=.36*tN*bTide+.22*nFine*bDetail;
        float splashTop=clamp(mix(1.30,2.40,rockExp)+tideVar,.65,2.85);
        float coastBare=1.-.85*cover;
        coastWet=(1.-smoothstep(.26,splashTop,p.z))*coastBare;
        color*=mix(vec3(1.),vec3(.50,.53,.56),coastWet);
        // Dark intertidal kelp/wrack & black Verrucaria lichen tide-line (0.15..0.80 m).
        float bandZ=p.z-.22*tideVar;
        float tideBand=smoothstep(.04,.24,bandZ)*(1.-smoothstep(.55,.94,bandZ))*coastBare;
        tideBand*=.45+.55*smoothstep(-.35,.40,tN*bTide+.45*nMeso);
        color=mix(color,vec3(.018,.023,.014),tideBand*.56);
    }

    // Wet Skye basalt & coastal splash collar catch crisp glossy dielectric sheen;
    // damp peat/sphagnum flushes show subtle damp glint against matte highland heather.
    float wetRock=max(water*(1.-cover),coastWet);
    float F0=mix(mix(.042,mix(.024,.020,coastWet),wetRock),.024,cover);
    float alpha=mix(mix(.50,mix(.22,.14,coastWet),wetRock),mix(.78,.36,moorWet),cover);
    float glint=mix(.08*(1.-cover),.15,coastWet);
    float gAlpha=mix(.08,.06,coastWet);
    float specular=geologySurfaceShine(n,V,sun.xyz,n,footprint,F0,alpha,glint,gAlpha)
                  *mix(1.,mix(.14,.42,moorWet),cover*(1.-coastWet));
    return Geology(clamp(color,vec3(.006),vec3(.96)),n,0.,cover,specular);
}
