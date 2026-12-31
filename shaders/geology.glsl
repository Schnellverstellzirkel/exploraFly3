// World-space material evaluated in both the primary and reflected land passes.
// Generated joint and rubble fields, frame definitions and measurements in
// research/geology. Include after stone.glsl, with a unit direction sun.xyz.
#ifndef GEOLOGY_INPUT
#ifdef MIRRORED
layout(binding=13) uniform sampler2D geologyLayers;
#else
layout(binding=16) uniform sampler2D geologyLayers;
layout(binding=15) uniform sampler2D geologyBlocks;
#endif

#endif

struct Geology {
    vec3 albedo;
    vec3 normal;
    float snow;
    float tundra;
    float specular; // Direct response includes the incident cosine.
};

#include "geology_masks.glsl"

// The main outcrop field blends two toroidal offsets per plane.
// The broad and crystal bands use one warped sample per plane.
Rock foliation(vec3 q,vec3 N,vec3 lod,float threshold,float rate) {
    // One slanted family of phase transitions crosses every principal
    // repeat axis. Adjacent spans agree exactly at their shared boundary.
    vec3 from,to;
    vec2 weight=geologyBlend(q,rate,from,to);
    vec3 a=N*N;
    a.z=max(0.,a.z-threshold);
    // Remove nearly edge-on projections continuously. A zero weight
    // skips both phase samples on that face.
    a=max(a*a-.0025,vec3(0.));
    a*=inversesqrt(max(1.e-6,dot(a,a)));
    vec4 x=vec4(0.),y=vec4(0.),z=vec4(0.);
    if(a.x>0.) {
        x=rate>0.?geologyTap(geologyLayers,q.yz,lod.x,from.yz,to.yz,weight)
                 :textureLod(geologyLayers,q.yz,lod.x);
    }
    if(a.y>0.) {
        vec2 uv=q.xz+vec2(.73,0.);
        y=rate>0.?geologyTap(geologyLayers,uv,lod.y,from.xz,to.xz,weight)
                 :textureLod(geologyLayers,uv,lod.y);
    }
    if(a.z>0.) {
        z=rate>0.?geologyTap(geologyLayers,q.xy,lod.z,from.xy,to.xy,weight)
                 :textureLod(geologyLayers,q.xy,lod.z);
    }
    vec3 grad=vec3(0.,x.rg-.5)*a.x + vec3(y.r-.5,0.,y.g-.5)*a.y
             +vec3(z.rg-.5,0.)*a.z;
    vec2 sampleBA=x.ba*a.x+y.ba*a.y+z.ba*a.z;
    sampleBA-=vec2(.492,.5)*(dot(a,vec3(1))-1.);
    float ratio=sampleBA.x*(255./128.);
    return Rock(grad*2.,ratio*ratio,sampleBA.y);
}

#include "geology_specular.glsl"
#if !defined(GEOLOGY_INPUT) && !defined(MIRRORED)
#include "grass.glsl"
#endif

#ifndef MIRRORED
// Alpine melt hollows, 0.27 by 0.39 m nominal lattice. The soft minimum
// of smoothly joined depressions gives both the local slope and the
// position relative to the rim. Scatter and ground exposure vary inside.
vec3 meltCups(vec2 p) {
    const mat2 frame=mat2(.8,.6,-.6,.8);
    const vec2 scale=vec2(1./.39,1./.27);
    vec2 samplePoint=(p*frame)*scale;
    ivec2 tile=ivec2(floor(samplePoint));
    vec2 q=fract(samplePoint)-.5;
    vec3 surface=vec3(0.);
    float sum=0.;
    for(int y=-1;y<=1;++y) {
        for(int x=-1;x<=1;++x) {
            ivec2 cell=tile+ivec2(x,y);
            int seed=int(uint(cell.x)*1597334677u+uint(cell.y)*3812015801u);
            vec3 jitter=geologyPhase(seed)-.5;
            vec2 d=q-vec2(x,y)-jitter.xy*.98;
            float radius=dot(d,d)-.22*jitter.z;
            float weight=exp2(-21.*radius);
            surface+=vec3(-d,radius)*weight;
            sum+=weight;
        }
    }
    surface/=max(1.e-18,sum);
    vec2 slope=frame*(surface.xy*scale*.26);
    return vec3(slope,smoothstep(.02,.36,surface.z));
}
#endif

// Aperiodic C2 gradient noise (value, d/dx, d/dy) and analytic MTF low-pass
// for band-limited coastal splash, fjord meltwater chutes, sastrugi & crevasses.
vec2 geoHash2(ivec2 cell) {
    uvec2 q=uvec2(cell)*uvec2(1597334677u,3812015801u);
    q^=q.yx>>15u;
    q*=uvec2(2246822519u,3266489917u);
    q^=q.yx>>13u;
    return vec2(q&65535u)*(2./65535.)-1.;
}

vec3 geoNoiseD(vec2 p) {
    vec2 pi=floor(p);
    vec2 f=p-pi;
    ivec2 i=ivec2(pi);
    vec2 u=f*f*f*(f*(f*6.-15.)+10.);
    vec2 du=30.*f*f*(f*(f-2.)+1.);
    vec2 ga=geoHash2(i);
    vec2 gb=geoHash2(i+ivec2(1,0));
    vec2 gc=geoHash2(i+ivec2(0,1));
    vec2 gd=geoHash2(i+ivec2(1,1));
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

// Fast aperiodic scalar value noise in [-1, 1] (~1/3 the ALU & VGPRs of geoNoiseD
// when analytic gradients are not needed).
float geoHash1(ivec2 cell) {
    uint h=uint(cell.x)*374761393u+uint(cell.y)*668265263u;
    h=(h^(h>>13u))*1274126177u;
    return float((h^(h>>16u))&65535u)*(1./65535.);
}

float geoVal(vec2 p) {
    vec2 pi=floor(p);
    vec2 f=p-pi;
    ivec2 i=ivec2(pi);
    vec2 u=f*f*(3.-2.*f);
    float a=geoHash1(i);
    float b=geoHash1(i+ivec2(1,0));
    float c=geoHash1(i+ivec2(0,1));
    float d=geoHash1(i+ivec2(1,1));
    return mix(mix(a,b,u.x),mix(c,d,u.x),u.y)*2.-1.;
}

float geoBand(float wavelength,float fp) {
    float r=fp/max(.001,wavelength);
    return exp2(-4.6*r*r);
}

Geology geology(vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,vec4 survey) {
    const mat3 R=geologyFrame;
    vec3 q=p*R;
    vec3 N=macro*R;
    // Orthogonal ray cone projected onto the tangent plane, then the
    // three material planes. The sum of squared singular values of
    // each 2x2 map is (1 - vi² + 2 c ni vi) / c². Their product in
    // absolute value is |ni| / c. Use the arithmetic mean radius.
    float cosine=max(.12,dot(macro,V));
    float minorRadius=footprint*sqrt(max(.18,cosine));
#if !defined(GEOLOGY_INPUT) && !defined(MIRRORED)
    // A perspective pixel subtends cos(theta)^3 times the solid angle
    // of the central pixel. Preserve area when converting to a cone.
    float axial=clamp(-dot(V,lens.forward.xyz),.5,1.);
    float factor=axial*sqrt(axial);
    minorRadius*=factor;
    footprint*=factor;
#endif
    float cone=minorRadius/cosine;
    vec3 v=V*R;
    vec3 sum2=1.-v*v+2.*cosine*(N*v+abs(N));
    vec3 bandwidth=.5*cone*sqrt(max(vec3(.09),sum2));
    const vec3 frequency=geologyFrequency;
    vec3 bed=q*frequency;
    const float span=177.;
    vec3 lod=log2(max(vec3(.01),1024.*bandwidth/span))+.16;
    vec4 drift;
    vec3 deform=geologyDeform(geologyLayers,q,drift);
    bed+=deform*68.0;
    Rock facies=foliation(bed/span,N,lod,0.2,2.0);
    float rockiness=1.-smoothstep(.72,.98,macro.z);
    vec3 grad=R*(frequency*facies.slope);
    float ratio=facies.ratio;
    float deposit=facies.relief;
#ifndef MIRRORED
    // Larger bedding and regional joints carry variation beyond the
    // footprint where the individual fragments merge into diffuse rock.
    const float broad=1127.;
    vec3 lod2=lod+log2(span/broad)+.36;
    Rock wall=foliation((q+deform*132.)/broad,N,lod2,0.,0.);
    float strength=mix(.26,.64,smoothstep(.57,5.,footprint));
    // As the mesh and pixel footprints grow, transfer part of the
    // unresolved slope variance to the broad layer. Keep the pigment
    // tied to the same world positions at every level.
    float slopeWeight=mix(.14,.74+.09*rockiness*rockiness*rockiness,
                          smoothstep(.47,3.35,footprint));
    slopeWeight*=1.-.1*smoothstep(5.,12.,footprint);
    grad+=R*wall.slope*slopeWeight;
    ratio*=mix(1.,wall.ratio,strength);
    deposit+=.34*(wall.relief-.5);
#endif
    vec3 spark=vec3(0.);
    float talus=0.;
#ifndef MIRRORED
    // Where the snowpack buries all debris, skip the exposed field.
    float visible=1.-smoothstep(.85,.96,survey.g);
    if(footprint<4. && visible>0.) {
        vec3 r=vec3(-p.y,p.x,p.z)+deform*.5+facies.relief*.37;
        Rock small=sampleRock(r,macro.yxz,22.0,footprint,false);
        float closeup=visible*(1.-smoothstep(.3,4.,footprint));
        spark=vec3(small.slope.y,-small.slope.x,small.slope.z);
        grad+=spark*0.55*closeup;
        spark*=visible;
        ratio*=mix(1.,small.ratio,0.55*closeup);
        deposit+=.3*(small.relief-.6)*closeup;

        // Rubble collects below breaks of slope, near the angle of repose,
        // in high block fields and at low exposed beaches. Fade into the
        // underlying folded bed before the projected fragments disappear.
        float repose=smoothstep(.64,.79,macro.z)*(1.-smoothstep(.85,.99,macro.z));
        float concave=1.-smoothstep(.34,.57,shape.a);
        float supply=smoothstep(.14,.72,1.08-shape.a-.85*(deposit-.5));
        float alpine=smoothstep(820.,1470.,p.z);
        float stock=max(repose+.35*concave,.52*alpine*smoothstep(.89,.99,macro.z));
        stock=max(stock,.84*(1.-smoothstep(1.2,6.,p.z)));
        float loose=clamp(1.15*stock*(.32+.92*supply),0.,1.);
        const float s=59.;
        vec2 uv=(p.xy+deform.xy*21.+(drift.ba-.5)*8.)/s;
        float level=log2(max(.01,1024.*footprint/s))+0.19;
        vec4 a=textureLod(geologyBlocks,uv,level);
        float flake=a.b*(255./128.);
        loose*=visible*(1.-smoothstep(.5,4.,footprint));
        talus=loose;
        float nearView=1.-smoothstep(.08,1.3,footprint);
        float fragments=1.-smoothstep(.25,1.4,footprint);
        grad=mix(grad,vec3(a.rg*2.-1.,0.),loose*(.27+.54*fragments));
        deposit+=.71*loose*(a.a-.5);
        float mixAmount=loose*0.73;
        ratio*=mix(1.,flake*flake,mixAmount);
        ratio=mix(ratio,flake*flake,mixAmount*nearView*.90);
        if(footprint<.55) {
            // At 20-150 m AGL and ground scale, keep broken gravel and
            // mineral seams resolved before handing off to coarse talus.
            vec2 stones=(p.xy+deform.xy*.36+.052*a.rg+.081*small.slope.xy)/5.63;
            float microLevel=log2(max(.01,1024.*footprint/5.63))+.08;
            vec4 fleck=textureLod(geologyBlocks,stones,microLevel);
            float coarse=visible*(1.-smoothstep(.02,.55,footprint));
            float sand=coarse*mix(.17,.95,loose);
            grad+=vec3(fleck.rg*2.-1.,0.)*sand;
            float grain=fleck.b*(255./128.);
            ratio*=mix(1.,grain*grain,sand*.90);
            // Mineral seams and small crystals on weathered bedrock.
            vec3 fine=(q+deform*3.6+facies.slope*.048)/5.7;
            vec3 fineLod=lod+log2(span/5.7)+.06;
            Rock chips=foliation(fine,N,fineLod,0.,0.);
            float fraction=coarse*(1.-.88*loose);
            grad+=R*chips.slope*(.67*fraction);
            ratio*=mix(1.,chips.ratio,.58*fraction);
            spark=mix(spark,R*chips.slope,.81*fraction);
        }
    }
#endif
    // A tangent surface gradient keeps the perturbation on the same
    // hemisphere as the terrain, even when projections change weight.
    float gscale=.75*rockiness+.64;
    vec3 g=grad*gscale;
    vec3 dnormal=g-macro*dot(macro,g);
    vec3 n=normalize(macro+dnormal);
    // Fractional vegetation from July NDVI. Near the camera, crevices
    // have the first opportunity to shelter soil and small alpine plants.
    float F=geologyGreen(survey.r);
    float occupant=geologyOccupant(deposit,dnormal.z,shape.a);
    float softness=mix(.08,.44,smoothstep(.15,4.,footprint));
    float cover=smoothstep(-softness,softness,F-occupant);
    float coverage=mix(F,cover,3.56*F*(1.-F)*(1.-smoothstep(.15,5.,footprint)));
    float lichen=1.-smoothstep(.24,.8,survey.r+.28*(deform.z-.5*deform.x));
    vec3 grass=mix(vec3(.059,.102,.039),vec3(.148,.136,.049),lichen);
    vec3 rock=mix(vec3(.124,.123,.116),vec3(.185,.174,.144),smoothstep(.27,.72,facies.relief));
    // The survey stores sqrt(2.5 × corrected visible reflectance).
    // Modulate each endmember relative to the measured spectral median.
    float reflectance=survey.a*survey.a*.4;
    float correction=clamp(reflectance/mix(.13,.056,F),.46,1.68);
    vec3 color=mix(rock,grass,coverage);
    color*=mix(1.,correction,.5);
    float contrast=.92*mix(1.,.69,coverage);
    contrast*=mix(1.,.76,smoothstep(.65,4.,footprint));
    float deltaValue=contrast*(sqrt(max(.0,ratio))-1.);
    float modulation=1.+deltaValue/(1.+(.16+.48*max(0.,deltaValue))*abs(deltaValue));
    color=clamp(color*modulation*modulation,vec3(.008),vec3(.70));
#if !defined(GEOLOGY_INPUT) && !defined(MIRRORED)
    // The highest meadow plants give way to a short alpine sward.
    if(coverage>.001 && footprint<.85 && p.z>490.) {
        float amount=coverage*smoothstep(490.,960.,p.z)*(1.-smoothstep(.2,.85,footprint));
        float level=log2(max(.01,512.*footprint/2.5))+.08;
        vec4 blades=grassField((p.xy-20480.)/2.5,level,0.);
        float leaf=max(.18,1.+blades.b*(255./96.));
        vec3 chroma=1.+vec3(-1.543924,.598632,-1.383707)*blades.a*(255./384.);
        color*=mix(vec3(1.),leaf*chroma,amount*.85);
        vec3 herb=vec3(blades.rg*((255./128.)/leaf),0.);
        n=normalize(n+(herb-macro*dot(macro,herb))*(amount*.79));
    }
#endif
    float ao=mix(.91746,1.14804,smoothstep(.13,.79,shape.a));
    color*=ao;
    color*=1.+.78*(n.z-macro.z)/(1.+macro.z);
    float snow=0.,wet=0.,iceMask=0.;
    if(survey.g>0.) {
        // Estimate seasonal survival 23 days after the 8 June survey.
        // Interpolate to mid-June, then sort drifts into hollows and shelves.
        // At distance return to the fractional snow area of the survey cell.
        float fraction=geologySurvival(p.z,survey);
        float edge=geologyMargin(fraction,deposit,dnormal.z,macro,shape.a);
        float width=min(.37,.036+.034*footprint);
        snow=smoothstep(-width,width,edge);
        snow=mix(snow,fraction,smoothstep(3.,16.,footprint));
        float rim=(1.-smoothstep(.0,min(.47,.16+width),abs(edge)))*0.63;
        color*=1.-.49*rim;
        n=normalize(mix(n,macro,snow*.65));
        // Bright July spectra with little vegetation suggest persistent ice.
        // The steeper faces expose bluer ice below the snow and firn.
        float permanent=smoothstep(.74,.97,survey.a)*(1.-smoothstep(.01,.19,survey.r));
        float blueIce=permanent*(1.-smoothstep(.39,.79,macro.z));
        float pore=smoothstep(.22,.82,deposit);
        vec3 grain=mix(vec3(.857,.898,.92),vec3(.921,.945,.96),pore);
        grain=mix(grain,vec3(.26,.55,.74)*(.78+.32*pore),blueIce);
        if(snow>.05) {
            // #49 Glacier blue subsurface scattering (SSS) on compressed ice faces
            // and backlit/grazing alpine snow rims (red absorbs ~100x faster than blue).
            float backLit=pow(clamp(.5+.5*dot(-V,sun.xyz),0.,1.),2.4);
            float grazeRim=pow(1.-clamp(dot(n,V),0.,1.),2.2);
            float shadowSide=1.-smoothstep(.05,.65,max(0.,dot(n,sun.xyz)));
            float sssGlow=(.58*blueIce+.18*permanent)
                         *(.26+.74*max(backLit*grazeRim,shadowSide*.55+.35*grazeRim));
            grain=mix(grain,grain*vec3(.64,.93,1.09)+vec3(.015,.075,.125)*blueIce,
                      clamp(sssGlow,0.,.72));
#ifndef MIRRORED
            // Fractured transverse crevasse striations across flowing glacier tongues.
            // Strictly monotonic warped iso-elevation bands align perpendicular to flow (zero bullseyes).
            float crevSlope=smoothstep(.34,.56,macro.z)*(1.-smoothstep(.82,.94,macro.z));
            float crevZone=permanent*smoothstep(480.,820.,p.z)*max(blueIce*.88,crevSlope);
            if(crevZone>.02) {
                float cCluster=geoVal(p.xy*(1./95.)+deform.xy*.45);
                float bandGate=smoothstep(-.16,.40,cCluster+.25*deform.z);
                float bCrev=geoBand(5.5,footprint);
                float zTrans=(p.z+deform.x*16.+deform.y*10.+cCluster*6.5)*(1./11.5);
                float f1=abs(fract(zTrans)-.5);
                float crack1=(1.-smoothstep(.03,.17,f1))*bandGate;
                float bCrev2=geoBand(2.4,footprint);
                float f2=abs(fract(zTrans*2.47+.37+.22*cCluster)-.5);
                float crack2=(1.-smoothstep(.04,.16,f2))*bandGate*bCrev2*.55;
                // Energy-conserving LOD transition to spatial mean so distance shading stays bias-free.
                float resolvedCrev=clamp((crack1+crack2)*bCrev+.16*bandGate*(1.-bCrev),0.,1.)*crevZone;
                grain=mix(grain,vec3(.07,.24,.39),resolvedCrev*.78);
                blueIce=max(blueIce,resolvedCrev*.72);
                if(bCrev>.01) {
                    float lipSign=(fract(zTrans)<.5)?1.:-1.;
                    float lipMask=smoothstep(.02,.08,f1)*(1.-smoothstep(.10,.22,f1))
                                 *bandGate*crevZone*bCrev;
                    vec3 crevGrad=vec3(0.,0.,lipSign*.42*lipMask);
                    n=normalize(n+(crevGrad-macro*dot(macro,crevGrad)));
                }
            }
            // Wind-carved sastrugi: meso snowdrifts (< 14 m) + crisp micro-ridges (< 4.5 m).
            if(footprint<14.) {
                const vec2 wAlong=vec2(.82,.5723635);
                const vec2 wAcross=vec2(-.5723635,.82);
                vec2 wp=p.xy+deform.xy*16.;
                vec2 sw=vec2(dot(wp,wAlong),dot(wp,wAcross));
                float sWeight=snow*(1.-.55*blueIce)*smoothstep(.35,.78,macro.z);
                vec2 sSlope=vec2(0.);
                float ridgeShade=0.;
                // Meso wind-swept snow waves (~10.5 m across-wind, ~38 m along-wind).
                float bSM=geoBand(10.5,footprint);
                if(bSM>.01) {
                    vec3 snM=geoNoiseD(vec2(sw.x*(1./38.),sw.y*(1./10.5)));
                    vec2 sgM=wAlong*(snM.y*(1./38.))+wAcross*(snM.z*(1./10.5));
                    sSlope+=sgM*(1.75*bSM)*sWeight;
                    ridgeShade+=snM.x*.048*bSM*sWeight;
                }
                if(footprint<4.5) {
                    float bS1=geoBand(3.4,footprint);
                    vec3 sn1=geoNoiseD(vec2(sw.x*(1./12.5),sw.y*(1./3.4)));
                    vec2 sg1=wAlong*(sn1.y*(1./12.5))+wAcross*(sn1.z*(1./3.4));
                    float bS2=geoBand(1.15,footprint);
                    vec2 sg2=vec2(0.);
                    float sVal2=0.;
                    if(bS2>.01) {
                        vec3 sn2=geoNoiseD(vec2(sw.x*(1./3.8)+3.7,sw.y*(1./1.15)-2.1)+sn1.x*.35);
                        sg2=wAlong*(sn2.y*(1./3.8))+wAcross*(sn2.z*(1./1.15));
                        sVal2=sn2.x;
                    }
                    vec2 microSlope=(sg1*(.82*bS1)+sg2*(.24*bS2))*sWeight;
                    sSlope+=microSlope;
                    ridgeShade+=(sn1.x*.052*bS1+sVal2*.026*bS2)*sWeight;
                    // Populate snow crystal facet orientation for band-limited micro-sparkle.
                    if(footprint<1.6) {
                        float bCryst=geoBand(.45,footprint);
                        vec3 cN=geoNoiseD(p.xy*(1./.55)+vec2(11.3,-7.9));
                        vec3 cSpark=vec3(cN.yz*(.32*bCryst)+microSlope*1.2,0.);
                        spark=mix(spark,cSpark,snow*(1.-smoothstep(.3,1.6,footprint)));
                    }
                }
                vec3 sGrad=vec3(sSlope,0.);
                n=normalize(n+(sGrad-macro*dot(macro,sGrad)));
                // Zero-mean directional crest brightening vs cool-blue trough shading.
                grain*=1.+ridgeShade*vec3(1.20,.95,.78);
            }
#endif
        }
#ifndef MIRRORED
        if(footprint<.31 && snow>.001) {
            // Seasonal hollows lose contrast through snow transport and
            // ice exposure. Limit this term to resolved surface structure.
            float scale=(1.-smoothstep(.018,.31,footprint))*(1.-.65*blueIce);
            vec4 erode=textureLod(geologyBlocks,(p.xy+deform.xy)/61.,2.8);
            vec2 scour=vec2(erode.b,erode.a)-.5;
            vec3 bowl=meltCups(p.xy-20480.+deform.xy*.33+scour*.48+spark.xy*.021);
            vec3 slope=vec3(bowl.xy,0.);
            float depth=.34+.59*pore+.35*erode.a;
            spark=mix(spark,slope,snow*scale);
            n=normalize(n+(slope-macro*dot(macro,slope))*scale*depth*snow);
            float trough=clamp(1.-bowl.z+.7*scour.x+.6*scour.y,0.,1.4);
            float wetDirt=trough*(.036+.12*(1.-permanent));
            wetDirt+=.18*clamp(1.-sqrt(ratio),-.18,1.);
            grain*=1.-scale*wetDirt*vec3(1.,.88,.75);
        }
#endif
        // Subtle dirty lateral moraine grit & ablation debris along snow-rock margins.
        float marginBand=smoothstep(.02,.32,snow)*(1.-smoothstep(.38,.90,snow));
        float ablation=1.-smoothstep(1150.,1650.,p.z);
        float debrisMask=marginBand*(.38+.62*ablation)*(1.-.55*pore);
        float gritVar=clamp(.5+.5*(1.-sqrt(max(.01,ratio)))+.35*(.5-deposit),0.,1.);
        grain=mix(grain,vec3(.21,.20,.185),debrisMask*(.24+.32*gritVar));

        color=mix(color,grain,snow);
        iceMask=blueIce*snow;
        wet=max(blueIce,rim*(1.-snow));
    }
    // Concave seepage gullies darken bare rock subtly and lift its sheen.
    float concaveGully=1.-smoothstep(.26,.44,shape.a);
    float bareRock=(1.-coverage)*(1.-snow);
    float damp=concaveGully*bareRock*.34;
    color*=1.-.18*damp;
    wet=max(wet,damp*.72);

    // #48 Norwegian fjord glacial meltwater waterfalls & dark vertical wet cliff seepage.
    // Driven by incised concave drainage gullies on steep fjord rock walls (45..1150 m).
    float cliffWall=1.-smoothstep(.46,.72,macro.z);
    float fallElev=smoothstep(38.,75.,p.z)*(1.-smoothstep(1040.,1160.,p.z));
    float chuteZone=concaveGully*cliffWall*fallElev*(1.-.82*coverage)*(1.-snow);
    if(chuteZone>.005) {
#ifdef MIRRORED
        float seepMask=clamp(chuteZone*(.55+.45*facies.relief),0.,1.);
        color*=mix(vec3(1.),vec3(.40,.42,.46),seepMask*.85);
        wet=max(wet,seepMask*.92);
#else
        vec2 wallXY=p.xy+deform.xy*12.;
        // Strictly vertical drainage stream-line locator (~68 m spacing, ~520 m vertical coherence):
        // zero-crossings locate long straight vertical cascades & seepage chutes
        // without curving sideways into dashes or smearing white across cliff walls.
        float streamA=geoVal(vec2(dot(wallXY,vec2(.84,.54))*(1./68.),p.z*(1./520.)));
        float streamB=geoVal(vec2(dot(wallXY,vec2(-.54,.84))*(1./68.)+3.7,p.z*(1./520.)));
        float streamLine=.72*streamA+.72*streamB;
        float absStream=abs(streamLine);
        // Dark vertical wet cliff seepage chutes (broad ~14-24 m dark wet gneiss bands).
        float bSeep=geoBand(5.0,footprint);
        float chuteTrack=1.-smoothstep(.04,.30,absStream);
        float sFine=geoVal(vec2(dot(wallXY,vec2(.62,-.78))*(1./12.),p.z*(1./95.)));
        float seepFingers=smoothstep(-.25,.35,sFine*bSeep+.15*(1.-bSeep));
        float seepMask=clamp(chuteZone*(.35+.65*chuteTrack)*(.55+.45*seepFingers),0.,1.);
        // Physically darken saturated wet gneiss & raise glossy wet sheen.
        color*=mix(vec3(1.),vec3(.36,.39,.43),seepMask*.90);
        wet=max(wet,seepMask*.95);

        // Slender silver-white glacial waterfall ribbons ONLY inside deep incised
        // concave drainage gullies (shape.a < 0.39) along narrow ~2-5 m vertical threads.
        float coreGully=1.-smoothstep(.16,.39,shape.a);
        float coreSteep=1.-smoothstep(.36,.64,macro.z);
        float activeChute=smoothstep(.02,.38,streamA-streamB*.55+deform.z*.45);
        // Crisp hair-thin vertical thread (~2.5-5 m wide, smoothly band-limited at distance).
        float threadWidth=mix(.026,.046,smoothstep(1.,6.,footprint));
        float slenderThread=(1.-smoothstep(.006,threadWidth,absStream))
                           *geoBand(1.5,footprint*.35);
        float ribbonBase=coreGully*coreSteep*fallElev*(1.-.90*coverage)*(1.-snow)
                        *activeChute*slenderThread;
        if(ribbonBase>.015) {
            // Frame the white cascade thread inside a tight dark wet splash apron.
            wet=max(wet,clamp(ribbonBase*2.5,0.,1.));
            float froth=1.;
            vec3 fallNormal=vec3(0.);
#if !defined(GEOLOGY_INPUT)
            // Band-limited downward-flowing aerated cascade billows (p.z + options.x * speed).
            float bFlow1=geoBand(2.2,footprint);
            if(bFlow1>.01) {
                float flowT=options.x;
                vec3 fl1=geoNoiseD(vec2(dot(wallXY,vec2(.84,.54))*(1./2.6),
                                        (p.z+flowT*12.5)*(1./6.2)));
                float bFlow2=geoBand(.90,footprint);
                float fl2v=0.;
                vec2 fl2g=vec2(0.);
                if(bFlow2>.01) {
                    vec3 fl2=geoNoiseD(vec2(dot(wallXY,vec2(-.54,.84))*(1./1.1),
                                            (p.z+flowT*17.5)*(1./2.6)+7.3));
                    fl2v=fl2.x;
                    fl2g=fl2.yz;
                }
                froth=clamp(1.+.34*fl1.x*bFlow1+.22*fl2v*bFlow2,.48,1.45);
                vec2 sprayXY=(vec2(.84,.54)*fl1.y*(1./2.6)*bFlow1
                             +vec2(-.54,.84)*fl2g.x*(1./1.1)*bFlow2)*.38;
                fallNormal=vec3(sprayXY,(fl1.z*(1./6.2)*bFlow1+fl2g.y*(1./2.6)*bFlow2)*.42);
            }
#endif
            float cascade=clamp(smoothstep(.02,.32,ribbonBase)*froth,0.,1.);
            vec3 foamColor=mix(vec3(.60,.68,.74),vec3(.82,.86,.90),cascade);
            color=mix(color,foamColor,cascade*.88);
            n=normalize(n+(fallNormal-macro*dot(macro,fallNormal))*cascade);
            wet=max(wet,cascade*.88);
        }
#endif
    }

    // #47 Intertidal wet-rock coastal splash zone (0..~2.5 m above sea level).
    // Strictly gated near sea level so elevated inland lakes & valleys are unaffected.
    float splashWet=0.;
    if(p.z<3.2 && snow<.95) {
        float rockExposure=1.-smoothstep(.55,.95,macro.z);
        float tideVar=.28*(facies.relief-.5);
#ifndef MIRRORED
        float bTide=geoBand(4.0,footprint);
        float tideN=geoVal(p.xy*(1./16.)+deform.xy*2.5);
        tideVar+=.36*tideN*bTide;
#endif
        float splashTop=clamp(mix(1.35,2.40,rockExposure)+tideVar,.65,2.85);
        float coastBare=(1.-.85*coverage)*(1.-snow);
        splashWet=(1.-smoothstep(.28,splashTop,p.z))*coastBare;
        // Internal reflection darkening in water-filled rock pores (~0.50-0.58x albedo).
        color*=mix(vec3(1.),vec3(.50,.53,.56),splashWet);
        // Dark intertidal seaweed/wrack & marine mineral tide-line band (~0.15..0.75 m).
        float bandZ=p.z-.22*tideVar;
        float tideBand=smoothstep(.04,.24,bandZ)*(1.-smoothstep(.55,.95,bandZ))*coastBare;
        tideBand*=.45+.55*smoothstep(.15,.80,.5+.65*(facies.relief-.5)+.65*tideVar);
        vec3 wrack=vec3(.020,.025,.015)*clamp(sqrt(max(.04,ratio)),.55,1.45);
        color=mix(color,wrack,tideBand*.56);
        wet=max(wet,splashWet);
    }

    color=clamp(color,vec3(.008),vec3(.96));
    vec3 glitter=normalize(n+spark*.69);
    float plant=coverage*(1.-snow);
    float rockVar=(facies.relief-.5)*.10;
    float dryAlpha=clamp(mix(.47,.59,1.-rockiness)+rockVar,.36,.68);
    float F0=mix(.042,.038,talus);
    float alpha=mix(dryAlpha,.62,talus);
    float glint=mix(.085,.115,talus);
    float gAlpha=mix(.085,.095,talus);
    // Snow/firn keeps a soft diffuse lobe plus crisp ice-crystal sparkle.
    F0=mix(F0,.018,snow);
    alpha=mix(alpha,.46,snow);
    glint=mix(glint,.18,snow);
    gAlpha=mix(gAlpha,.062,snow);
    // Wet rock, intertidal splash collar, and blue glacial ice show crisp low-roughness dielectric coats.
    float wetFilm=max(wet,iceMask);
    float glossyFilm=max(iceMask,splashWet*.85);
    F0=mix(F0,mix(.024,.020,glossyFilm),wetFilm);
    alpha=mix(alpha,mix(.18,.13,glossyFilm),wetFilm);
    glint=mix(glint,.16,max(wet*.55,iceMask));
    gAlpha=mix(gAlpha,.06,wetFilm);
    // Alpine grass, moss and peat stay velvety matte rather than waxy.
    F0=mix(F0,.024,plant);
    alpha=mix(alpha,.80,plant);
    glint*=1.-plant;
    float specular=geologySurfaceShine(n,V,sun.xyz,glitter,footprint,F0,alpha,glint,gAlpha)
                  *mix(1.,.14,plant);
    return Geology(color,n,snow,coverage,specular);
}
