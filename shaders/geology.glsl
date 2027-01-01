// World-space material evaluated in both the primary and reflected land passes.
// Generated joint and rubble fields, frame definitions and measurements in
// research/geology. Include after stone.glsl, with a unit direction sun.xyz.
#ifndef GEOLOGY_INPUT
#ifdef MIRRORED
layout(binding=13) uniform sampler2D geologyLayers;
#else
layout(binding=16) uniform sampler2D geologyLayers;
layout(binding=15) uniform sampler2DArray geologyBlocks;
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
#ifndef GEOLOGY_INPUT
#include "grass.glsl"
#ifndef MIRRORED
#include "heath.glsl"
#include "cushion.glsl"
#endif
#include "cascades.glsl"
#include "runup.glsl"
#endif

#include "joints.glsl"

#ifndef MIRRORED
// Split weathered grains from the smooth host pigment at walking scale.
// Reuse the rubble tile at mineral scale. Its slope and pigment share a
// footprint, so its dark grains light differently as the sun moves.
void rockGrains(vec3 p,vec3 macro,float phase,float footprint,float amount,
                inout vec3 color,inout vec3 n) {
    // Let the same folds that broke the host disturb the grain boundaries.
    vec3 t=p+phase*vec3(.47,-.39,.24);
    float level=log2(max(.01,1024.*footprint))-.08;
    // A broad shelf needs only the map projection. Roll over to the
    // wall charts before the projected area collapses. Normalise in
    // quadrature to preserve contrast through the transition.
    float shelf=smoothstep(.37,.69,abs(macro.z));
    vec3 w=vec3(smoothstep(.38,.77,abs(macro.xy))*(1.-shelf),shelf);
    w*=inversesqrt(dot(w,w));
    const vec3 mean=vec3(.5,.5,.477);
    vec3 slope=vec3(0.);
    float pigment=mean.b;
    if(w.z>0.) {
        vec3 c=(talusSample(t.xy,level).rgb-mean)*w.z;
        pigment+=c.b;
        slope.xy+=c.rg;
    }
    if(w.y>0.) {
        vec3 c=(talusSample(t.xz,level).rgb-mean)*w.y;
        pigment+=c.b;
        slope.xz+=c.rg;
    }
    if(w.x>0.) {
        vec3 c=(talusSample(t.yz,level).rgb-mean)*w.x;
        pigment+=c.b;
        slope.yz+=c.rg;
    }
    // Preserve the host hemisphere. Joint visibility and specular response
    // below both see the resolved mineral slope.
    vec3 tangent=2.*(slope-macro*dot(macro,slope));
    n=normalize(n+tangent*amount*1.68);
    // Two bright host layers can compound in the same square metre. Give
    // resolved inclusions part of that return, leaving dark seams intact.
    float lum=dot(color,vec3(.2126,.7152,.0722));
    float gain=.16+.84*(.14/max(.14,lum));
    float pale=smoothstep(.65,1.33,pigment*2.);
    vec3 grain=mix(vec3(.06,.085,.13),vec3(1.86,1.89,2.01),pale);
    color*=mix(vec3(1.),gain*grain,amount);
}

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

#include "ice.glsl"

Geology geology(vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,vec4 survey,vec2 cell,
                vec2 pointXY,out vec2 response) {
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
    vec3 lod=log2(max(vec3(.01),1024.*bandwidth/span))+.085;
    vec4 drift;
    vec3 deform=geologyDeform(geologyLayers,q,drift);
    bed+=deform*68.0;
    // Account for the extra footprint from trilinear reconstruction.
    // The finer mips carry larger slopes, so integrate the two bands
    // at the measured angular variance. See research/granite.
    float reconstruction=smoothstep(.55,2.2,footprint);
    Rock facies=foliation(bed/span,N,lod-.43*reconstruction,0.2,2.0);
    float rockiness=1.-smoothstep(.72,.98,macro.z);
    vec3 grad=R*(frequency*facies.slope);
    float ratio=facies.ratio;
    float deposit=facies.relief;
#ifndef MIRRORED
    // Larger bedding and regional joints carry variation beyond the
    // footprint where the individual fragments merge into diffuse rock.
    const float broad=1127.;
    vec3 lod2=lod+log2(span/broad)+.36-.90*reconstruction;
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
    grad*=1.-.28*reconstruction;
    vec3 spark=vec3(0.);
    float talus=0.;
#ifndef MIRRORED
    float blockSky=talusMean;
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

        float coarse=visible*(1.-smoothstep(.02,.55,footprint));
        // A map-view debris field stretches without bound where the
        // rock turns vertical. Limit it to surfaces that hold rubble,
        // with a margin beyond repose for unresolved ledges.
        if(macro.z>.57) {
            float support=smoothstep(.57,.77,macro.z);
            // Rubble collects below breaks of slope, near the angle of repose,
            // in high block fields and at low exposed beaches. Fade into the
            // underlying folded bed before the projected fragments disappear.
            float repose=smoothstep(.64,.79,macro.z)*(1.-smoothstep(.85,.99,macro.z));
            float concave=1.-smoothstep(.34,.57,shape.a);
            float supply=smoothstep(.14,.72,1.08-shape.a-.85*(deposit-.5));
            float alpine=smoothstep(820.,1470.,p.z);
            float stock=max(repose+.35*concave,.52*alpine*smoothstep(.89,.99,macro.z));
            stock=max(stock,.84*(1.-smoothstep(1.2,6.,p.z)));
            float loose=clamp(1.15*stock*(.32+.92*supply),0.,1.)*support;
            const float s=59.;
            vec2 uv=(p.xy+deform.xy*21.+(drift.ba-.5)*8.)/s;
            float level=log2(max(.01,1024.*footprint/s))+0.19;
            vec4 a=talusSample(uv,level);
            float flake=a.b*(255./128.);
            loose*=visible*(1.-smoothstep(.5,4.,footprint));
            talus=loose;
            // Project the talus horizon estimate from its measured height
            // and squared normal tilt. See research/lithic for the fit.
            vec2 face=a.rg*2.-1.;
            float openBlock=.88+.53*(a.a-.5)-.36*dot(face,face);
            blockSky=mix(clamp(openBlock,.0,1.),talusMean,smoothstep(.08,.7,footprint));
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
                vec4 fleck=talusSample(stones,microLevel);
                float sand=coarse*mix(.17*support,.95,loose);
                grad+=vec3(fleck.rg*2.-1.,0.)*sand;
                float grain=fleck.b*(255./128.);
                ratio*=mix(1.,grain*grain,sand*.90);
            }
        }
        if(footprint<.55) {
            // Mineral seams and small crystals on weathered bedrock.
            vec3 fine=(q+deform*3.6+facies.slope*.048)/5.7;
            vec3 fineLod=lod+log2(span/5.7)+.06;
            Rock chips=foliation(fine,N,fineLod,0.,0.);
            float fraction=coarse*(1.-.88*talus);
            grad+=R*chips.slope*(.67*fraction);
            ratio*=mix(1.,chips.ratio,.58*fraction);
            spark=mix(spark,R*chips.slope,.81*fraction);
        }
    }
#endif
    // A tangent surface gradient keeps the perturbation on the same
    // hemisphere as the terrain, even when projections change weight.
    float gscale=.81*rockiness+.64;
    vec3 g=grad*gscale;
    vec3 dnormal=g-macro*dot(macro,g);
    vec3 n=normalize(macro+dnormal);
    float F=rootedGround(survey,macro.z,shape.a);
    float bedLevel=deposit;
    float rise=dnormal.z;
    float form=shape.a;
#ifndef MIRRORED
    JointField joint=JointField(vec3(0.),1.,jointMean);
    float block=0.;
    float resolved=1.-smoothstep(1.8,4.,footprint);
    if(footprint<4. && F<1. && (visible>0. || macro.z<.26)) {
        joint=jointField(q+deform*26.,N,lod,macro);
        block=resolved*(1.-talus);
        float wallMix=block*(1.-smoothstep(.54,.94,macro.z))
                    *(1.-smoothstep(.5,2.4,footprint));
        // Cracks capture detritus. Give their openings priority over
        // the regional weathering surface on slopes without deep soil.
        bedLevel=mix(deposit,.5+.28*(deposit-.5)+.87*(joint.sky-jointMean),wallMix);
        rise=mix(rise,rise*.65+joint.slope.z,wallMix);
        form=mix(form,.5,.68*wallMix);
    }
#endif
    // Rooted stems spread foliage over adjacent rock. Weight by
    // potential stand area, with neither gain on open rock nor
    // double occupancy under an already closed stand.
    float growth=geologyGreen(survey.r);
    float belt=heathBelt(macro.z);
    float vigor=belt*smoothstep(.22,.62,survey.r);
    F=heathExtent(F,growth,belt);
    const vec4 standMean=vec4(0.,0.,.834,.49);
    vec4 heath=standMean;
#if !defined(GEOLOGY_INPUT) && !defined(MIRRORED)
    if(footprint<1.6 && F>0. && vigor>0.) {
        // Mean of the two tangent footprint radii projected onto the
        // horizontal chart. Its area per unit surface is macro.z.
        float width=.5*cone*sqrt(max(.09,1.-V.z*V.z+2.*cosine*macro.z*(1.+V.z)));
        float detail=1.-smoothstep(.82,1.6,footprint);
        heath=mix(standMean,heathField(p.xy+deform.xy*27.,width),detail);
        float fill=.76*growth*vigor*detail;
        heathBed(heath.a,fill,bedLevel,rise);
    }
#endif
    float coverage=vegetationCover(F,bedLevel,rise,form,footprint);
    float lichen=1.-smoothstep(.24,.8,survey.r+.28*(deform.z-.5*deform.x));
    vec3 grass=mix(vec3(.059,.102,.039),vec3(.148,.136,.049),lichen);
    vec3 rock=mix(vec3(.124,.123,.116),vec3(.185,.174,.144),smoothstep(.27,.72,facies.relief));
    // The survey stores sqrt(2.5 × corrected visible reflectance).
    // Modulate each endmember relative to the measured spectral median.
    float reflectance=survey.a*survey.a*.4;
    // The survey stores an area-integrated return. On vegetated cliffs
    // part of it comes from green matter anchored outside a given facet.
    // Infer a second population of weathered, absorptive surfaces.
    float expected=mix(.13,.056,F);
    float relative=clamp(reflectance/expected,.29,1.68);
    float moisture=smoothstep(.15,.80,growth)*(1.-smoothstep(.59,.91,macro.z));
    // Account for loss either as exposed crust or as a weak change in
    // the background, without applying both to the same loss.
    float loss=max(0.,1.-relative);
    float crust=moisture*(loss/.78);
    // A bright mixed observation includes the sun-facing crown.
    // Discount this part of the excess in the underlying mineral.
    float correction=max(.46,relative+moisture*loss-.8*growth*belt*max(0.,relative-1.));
    float absorb=crust;
    // Reserve the standing sward's area for the separate grass shader.
    // Mixing it in here too would count it twice on the same fragment.
#ifdef GEOLOGY_INPUT
    const float grassArea=0.;
#else
    float grassArea=coverage*standingGrass(macro.z,p.z);
#endif
    float mat=(coverage-grassArea)/max(1.e-5,1.-grassArea);

    float contrast=.96*mix(1.,.66,mat);
    contrast*=mix(1.,.88,smoothstep(.65,4.,footprint));
    float deltaValue=contrast*(sqrt(max(.0,ratio))-1.);
    float modulation=1.+deltaValue/(1.+(.16+.48*max(0.,deltaValue))*abs(deltaValue));
    float mineral=modulation*modulation;
    float pigment=mineral;
#ifndef MIRRORED
    float jointSky=jointMean;
    // The projected support doubles at each mip. The azimuthal cutoff
    // of a single opening broadens to a cosine over five levels.
    float aperture=clamp(.2*log2(3./max(.001,footprint)),0.,1.);
    if(block>0. && coverage<1.) {
        float exposed=block*(1.-coverage);
        // Share pigment variance between the large host bed and
        // freshly exposed faces. Keep the vegetation return separate.
        pigment=mix(mineral,joint.pigment*mix(1.,mineral,1.-.38*aperture),block);
        n=normalize(n+joint.slope*exposed);
        jointSky=mix(jointMean,joint.sky,resolved);
        float sink=(joint.sky-jointMean)*.56+(facies.relief-.5)*.49;
        float trace=smoothstep(-.19,.19,sink);
        absorb=mix(crust,rankCover(crust,trace,.19+.44*(1.-aperture)),block);
    }
#endif
    // A metre-scale footprint integrates many chipped grains. Resolve
    // their mean around the survey median and the larger host bed.
    // See research/granite for the measured variation at 10 to 80 m.
    vec3 outcrop=vec3(.147,.138,.118);
#ifndef MIRRORED
    outcrop*=1.+.62*(wall.relief-.5);
#endif
    float spread=max(0.,footprint-.5);
    float retain=.10+.90/(1.+2.*spread*spread);
    vec3 stoneColor=mix(outcrop,rock*pigment,retain);
    stoneColor*=mix(vec3(1.),vec3(.21,.23,.27),absorb);
    vec3 color=mix(stoneColor,grass*mineral,mat)*mix(1.,correction,.5);
    float clump=vigor*mat;
    if(clump>0.) {
        vec3 wood=mix(vec3(.080,.074,.025),vec3(.053,.102,.030),min(1.,heath.a));
        vec3 leaves=wood*(.42+1.04*heath.a)*(.82+.18*min(1.5,mineral));
        color=mix(color,leaves,clump);
        vec3 b=vec3(heath.xy,0.);
        n=normalize(mix(n,macro+1.95*(b-macro*dot(b,macro)),clump));
    }
    color=clamp(color,vec3(.008),vec3(.70));
#if !defined(GEOLOGY_INPUT) && !defined(MIRRORED)
    // The highest meadow plants give way to a short alpine sward.
    if(coverage>.001 && footprint<.42 && p.z>490.) {
        float amount=coverage*smoothstep(490.,960.,p.z)*(1.-smoothstep(.14,.42,footprint));
        float detail=1.-smoothstep(.014,.036,footprint);
        if(detail>0.) {
            // Retain subcell precision and follow the folds in the bed.
            vec2 local=mod(grid.anchor.xy*grid.eye.w,64.)+(grid.eye.xy+pointXY);
            vec3 tip=vec3(local,p.z)+facies.relief*vec3(.14,-.095,.071);
            heathCushions(tip,macro,footprint,amount*detail,clump,heath,color,n);
        }
        if(detail<1.) {
            amount*=1.-detail;
            float level=log2(max(.01,512.*footprint/2.5))+.08;
            vec4 blades=grassField((p.xy-20480.)/2.5,level,0.);
            float leaf=max(.18,1.+blades.b*(255./96.));
            vec3 chroma=1.+vec3(-1.543924,.598632,-1.383707)*blades.a*(255./384.);
            color*=mix(vec3(1.),leaf*chroma,amount*.85);
            vec3 herb=vec3(blades.rg*((255./128.)/leaf),0.);
            n=normalize(n+(herb-macro*dot(macro,herb))*(amount*.79));
        }
    }
#endif
    float snow=0.,wet=0.,iceMask=0.;
    if(survey.g>0.) {
        // Estimate seasonal survival 23 days after the 8 June survey.
        // Interpolate to mid-June, then sort drifts into hollows and shelves.
        // At distance return to the fractional snow area of the survey cell.
        float fraction=geologySurvival(p.z,survey);
        float edge=geologyMargin(fraction,deposit,dnormal.z,macro,shape.a);
        float width=min(.37,.036+.034*footprint);
        snow=smoothstep(-width,width,edge);
        snow=mix(snow,fraction,smoothstep(3.,16.,footprint))*smoothstep(-.05,.26,macro.z);
        float rim=(1.-smoothstep(.0,min(.47,.16+width),abs(edge)))*0.63;
        color*=1.-.49*rim;
        n=normalize(mix(n,macro,snow*.65));
        // A persistent bright patch in the July survey is more likely
        // to expose compact ice. The steeper patches retain less firn.
        float permanent=smoothstep(.74,.97,survey.a)*(1.-smoothstep(.01,.19,survey.r));
        float steep=1.-smoothstep(.48,.88,macro.z);
        float blueIce=permanent*steep;
        float pore=smoothstep(.22,.82,deposit);
        vec3 grain=mix(vec3(.82,.86,.89),vec3(.923,.946,.96),pore);
        grain=mix(grain,vec3(.35,.52,.62)*(.81+.32*pore),blueIce);
        if(snow>0. && footprint<22.) {
            vec3 slope=vec3(0.);
            float iceStress=permanent*(1.-smoothstep(.74,.982,macro.z));
            vec2 wind=p.xy-20480.+deform.xy*13.;
            if(iceStress>.01) {
                float seam=iceFracture(vec3(wind,p.z),macro.xy,footprint,iceStress,slope,grain);
                blueIce=max(blueIce,.73*seam);
            }
            float driftCover=(1.-.78*blueIce)*smoothstep(.18,.78,macro.z);
            if(driftCover>.01)
                snowDrift(wind,footprint,driftCover,slope,grain);
            n=normalize(n+(slope-macro*dot(macro,slope))*snow);
            spark=mix(spark,slope,snow);
        }
        // Preserve the mean visibility and impurity loss of unresolved
        // ablation hollows when their individual walls leave the image.
        float impurity=1.-.65*blueIce;
        float loss=(.28-.065*permanent)*impurity;
#ifndef MIRRORED
        if(footprint<.31 && snow>.001) {
            // Seasonal hollows lose contrast through snow transport and
            // ice exposure. Limit this term to resolved surface structure.
            float resolved=1.-smoothstep(.018,.31,footprint);
            float scale=resolved*impurity;
            vec4 erode=talusSample((p.xy+deform.xy)/61.,2.8);
            vec2 scour=vec2(erode.b,erode.a)-.5;
            vec3 bowl=meltCups(p.xy-20480.+deform.xy*.33+scour*.48+spark.xy*.021);
            vec2 crystal=(p.xy+.36*deform.xy+.093*scour+.018*bowl.xy)/6.43;
            vec4 facet=talusSample(crystal,log2(max(.01,167.*footprint)))-.5;
            float depth=.39+.46*pore+.96*erode.a;
            vec3 slope=vec3(bowl.xy*depth+facet.rg*1.52,0.);
            spark=mix(spark,slope,snow*scale);
            n=normalize(n+(slope-macro*dot(macro,slope))*scale*snow);
            // At a cup centre, walls cut off the lower sky. Use the
            // cosine-weighted opening of a cone, modulated by dust.
            float aspect=.68*depth*max(0.,1.-bowl.z+.36*scour.y);
            float occlusion=1./(1.+aspect*aspect);
            float dust=clamp(.16-.42*scour.x-.79*facet.b-.25*facet.a,.0,.58);
            float transmittance=occlusion*(1.-dust*(.99-.34*permanent));
            loss=mix(loss,(1.-transmittance)*impurity,resolved);
        }
#endif
        grain*=1.-loss*vec3(1.,.92,.84);
        // Subtle dirty lateral moraine grit & ablation debris along snow-rock margins.
        float marginBand=smoothstep(.02,.32,snow)*(1.-smoothstep(.38,.90,snow));
        float ablation=1.-smoothstep(1150.,1650.,p.z);
        float debrisMask=marginBand*(.38+.62*ablation)*(1.-.55*pore);
        float gritVar=clamp(.5+.5*(1.-sqrt(max(.01,ratio)))+.35*(.5-deposit),0.,1.);
        grain=mix(grain,vec3(.21,.20,.185),debrisMask*(.24+.32*gritVar));

        color=mix(color,grain,snow);
        iceMask=blueIce*snow;
        wet=max(iceMask,rim*(1.-snow));
    }
    float bareRock=(1.-coverage)*(1.-snow);
#ifndef MIRRORED
    float grains=bareRock*(1.-talus*.8)*(1.-wet*.5)*(1.-smoothstep(.006,.055,footprint));
    if(grains>0.) {
        // Absolute world coordinates can cost several mm per ulp. Reduce
        // the integer grid origin by whole tile periods before adding the
        // subcell eye offset and the high-precision camera-relative hit.
        vec2 local=pointXY;
#ifndef GEOLOGY_INPUT
        local=mod(grid.anchor.xy*grid.eye.w,64.)+(grid.eye.xy+pointXY);
#endif
        rockGrains(vec3(local,p.z),macro,facies.relief,footprint,grains,color,n);
    }
#endif
    // Concave seepage gullies darken bare rock subtly and lift its sheen.
    float concaveGully=1.-smoothstep(.26,.44,shape.a);
#ifndef MIRRORED
    float accessibility=mix(mix(jointSky,blockSky,talus),heath.b,clump);
    float incidence=max(.0,dot(n,sun.xyz));
    float light=jointBeam(incidence,accessibility,aperture);
    // Talus already carries relative hemispherical occlusion in pigment.
    // A mat inside a fissure does not remove its occluding lip.
    float escape=mix(.25,1.,smoothstep(.32,.89,macro.z));
    float recessed=(1.-snow)*(1.-(1.-clump)*coverage*escape);
    float sky=mix(mix(jointSky,talusMean,talus),heath.b,clump);
    response=mix(vec2(1.),vec2(light,sky),recessed);
#else
    response=vec2(mix(1.,jointMean,bareRock));
#endif
    float damp=concaveGully*bareRock*.34;
    color*=1.-.18*damp;
    wet=max(wet,damp*.72);

#ifndef GEOLOGY_INPUT
    if(p.z<1670. && macro.z<1. && footprint<18. && snow<1.)
        cascade(regionAt(cell),p,macro,footprint,snow,color,n,wet);
#endif

    float splashWet=0.;
#ifndef GEOLOGY_INPUT
    splashWet=runup(cell,p,macro,footprint,(1.-.85*coverage)*(1.-snow),1.,color);
    wet=max(wet,splashWet);
#endif
    color=clamp(color,vec3(.008),vec3(.96));
    vec3 glitter=normalize(n+(spark-n*dot(n,spark))*.69);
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
    float wetFilm=wet;
    float glossyFilm=max(iceMask,splashWet*.85);
    F0=mix(F0,mix(.024,.020,glossyFilm),wetFilm);
    alpha=mix(alpha,mix(.18,.13,glossyFilm),wetFilm);
    glint=mix(glint,.16,max(wet*.55,iceMask));
    gAlpha=mix(gAlpha,.06,wetFilm);
    // A small cuticle reflection on resolved tips. Broadening the
    // dielectric lobe filters the highlights back into the matte stand.
    float wax=0.;
#if !defined(GEOLOGY_INPUT) && !defined(MIRRORED)
    // Same onset as the upright alpine shoots in tufts.comp.
    wax=smoothstep(710.,950.,p.z)*(1.-smoothstep(.001,.025,footprint));
#endif
    F0=mix(F0,.024,plant);
    alpha=mix(alpha,mix(.80,.088,wax),plant);
    glint*=1.-plant;
    float specular=geologySurfaceShine(n,V,sun.xyz,glitter,footprint,F0,alpha,glint,gAlpha)
                  *mix(1.,.14+.09*wax,plant)*response.x;
    return Geology(color,n,snow,coverage,specular);
}
