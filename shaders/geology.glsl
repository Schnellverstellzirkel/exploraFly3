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

// Blend two overlapping phases around their common mean. L2-normalised
// weights approximately preserve variance through transitions.
vec4 geologyTap(vec2 q,float lod,vec2 a,vec2 b,vec2 w) {
    const vec4 mean=vec4(.5,.5,.49,.5);
    vec4 x=textureLod(geologyLayers,q+a,lod);
    vec4 y=textureLod(geologyLayers,q+b,lod);
    return mean+(x-mean)*w.x+(y-mean)*w.y;
}

// PCG RXS-M-XS output. Split into three 10-bit offsets on the 1024² tile.
vec3 geologyPhase(int seed) {
    uint h=uint(seed)*747796405u+2891336453u;
    h=((h>>((h>>28u)+4u))^h)*277803737u;
    h^=h>>22u;
    return vec3(uvec3(h,h>>10u,h>>20u)&1023u)*(1./1024.);
}

// The main outcrop field blends two toroidal offsets per plane.
// The broad and crystal bands use one warped sample per plane.
Rock foliation(vec3 q,vec3 N,vec3 lod,float threshold,float rate) {
    // One slanted family of phase transitions crosses every principal
    // repeat axis. Adjacent spans agree exactly at their shared boundary.
    float pos=dot(q,vec3(1.,-.791,.659))*rate;
    int i=int(floor(pos));
    vec3 from=geologyPhase(i), to=geologyPhase(i+1);
    float w=smoothstep(.02,.98,fract(pos));
    vec2 weight=normalize(vec2(1.-w,w));
    vec3 a=N*N;
    a.z=max(0.,a.z-threshold);
    // Remove nearly edge-on projections continuously. A zero weight
    // skips both phase samples on that face.
    a=max(a*a-.0025,vec3(0.));
    a*=inversesqrt(max(1.e-6,dot(a,a)));
    vec4 x=vec4(0.),y=vec4(0.),z=vec4(0.);
    if(a.x>0.) {
        x=rate>0.?geologyTap(q.yz,lod.x,from.yz,to.yz,weight)
                 :textureLod(geologyLayers,q.yz,lod.x);
    }
    if(a.y>0.) {
        vec2 uv=q.xz+vec2(.73,0.);
        y=rate>0.?geologyTap(uv,lod.y,from.xz,to.xz,weight)
                 :textureLod(geologyLayers,uv,lod.y);
    }
    if(a.z>0.) {
        z=rate>0.?geologyTap(q.xy,lod.z,from.xy,to.xy,weight)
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

Geology geology(vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,vec4 survey) {
    // Common dip axis, constrained by the 1 m residual gradients. Its
    // orthogonal complement defines the local strike and second joint set.
    const vec3 axis=normalize(vec3(-0.611,0.715,0.34));
    const vec3 side=normalize(cross(axis,vec3(1.,0.,0.)));
    const vec3 strike=cross(side,axis);
    const mat3 R=mat3(strike,side,axis);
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
    const vec3 frequency=vec3(1.,.87,1.);
    vec3 bed=q*frequency;
    const float span=177.;
    vec3 lod=log2(max(vec3(.01),1024.*bandwidth/span))+.16;
    vec4 drift=textureLod(geologyLayers,(q.xy+vec2(.43,-.29)*q.z)/2387.,5.2);
    vec3 deform=(vec3(drift.rg,drift.a)-.5)*vec3(2.,1.4,1.);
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
        float nearView=1.-smoothstep(.08,1.3,footprint);
        float fragments=1.-smoothstep(.25,1.4,footprint);
        grad=mix(grad,vec3(a.rg*2.-1.,0.),loose*(.27+.54*fragments));
        deposit+=.71*loose*(a.a-.5);
        float mixAmount=loose*0.73;
        ratio*=mix(1.,flake*flake,mixAmount);
        ratio=mix(ratio,flake*flake,mixAmount*nearView*.90);
        if(footprint<.25) {
            // At ground scale, add fine broken gravel between blocks.
            // One common world plane keeps the chips upright on shelves.
            vec2 stones=(p.xy+deform.xy*.36+.052*a.rg+.081*small.slope.xy)/5.63;
            float microLevel=log2(max(.01,1024.*footprint/5.63))+.02;
            vec4 fleck=textureLod(geologyBlocks,stones,microLevel);
            float coarse=visible*(1.-smoothstep(.016,.25,footprint));
            float sand=coarse*mix(.17,.95,loose);
            grad+=vec3(fleck.rg*2.-1.,0.)*sand;
            float grain=fleck.b*(255./128.);
            ratio*=mix(1.,grain*grain,sand*.90);
            // Mineral seams and small crystals on weathered bedrock.
            vec3 fine=(q+deform*3.6+facies.slope*.048)/5.7;
            vec3 fineLod=lod+log2(span/5.7);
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
    float F=clamp((survey.r-.08)/.76,0.,1.);
    F*=mix(1.,F,0.34);
    float rank=deposit-.5-.21*dnormal.z+.06*(shape.a-.5);
    float occupant=smoothstep(-.26,.26,rank);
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
    float snow=0.,wet=0.;
    if(survey.g>0.) {
        // Estimate seasonal survival 23 days after the 8 June survey.
        // Interpolate to mid-June, then sort drifts into hollows and shelves.
        // At distance return to the fractional snow area of the survey cell.
        float score=-1.72+.00106*(clamp(p.z,650.,1600.)-1100.)
                         +4.71*(survey.g-.5)-4.08*survey.r+4.68*(survey.a-.5);
        float retention=1./(1.+exp2(-1.4427*score));
        float fraction=survey.g*mix(1.,retention,.23);
        float driftMass=.08*macro.y+.08*(.5-shape.a)-.1*(1.-macro.z);
        float bias=.67*(.5-deposit)+.09*dnormal.z+driftMass;
        float width=min(.37,.036+.034*footprint);
        float edge=fraction-.5+4.*fraction*(1.-fraction)*bias;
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
        grain=mix(grain,vec3(.381,.574,.653)*(.79+.31*pore),blueIce);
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
        color=mix(color,grain,snow);
        wet=max(blueIce,rim*(1.-snow));
    }
    color=clamp(color,vec3(.008),vec3(.96));
    vec3 glitter=normalize(n+spark*.69);
    float specular=geologyShine(n,V,sun.xyz,glitter,footprint,wet,snow,coverage*(1.-snow));
    return Geology(color,n,snow,coverage,specular);
}
