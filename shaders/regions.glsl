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

// Smooth analytic MTF low-pass attenuation for an octave of wavelength lambda.
// Eliminates popping and Mach-speed shimmering while preserving crisp detail.
float desertBand(float wavelength,float fp){
    float r=fp/max(.001,wavelength);
    return exp2(-4.6*r*r);
}

// The imported 512 m residual DEM has a narrow east-west spectral
// peak at 94–101 cycles per tile. Cancel it with a symmetric pair at
// quarter wavelength, preserving the original spatial registration.
vec2 duneSlopePair(vec2 uv,float lod) {
    const vec2 dx=vec2(1.31/512.,0.);
    vec2 a=textureLod(grassScan,vec3(uv-dx,2.),lod).ba;
    vec2 b=textureLod(grassScan,vec3(uv+dx,2.),lod).ba;
    return (a+b-256./255.)*(255./384.);
}

vec2 duneRelief(vec2 uv,float lod) {
    vec3 a,b;
    vec2 w=geologyBlend(vec3(uv,0.),2.1,a,b);
    vec2 residual=duneSlopePair(uv+a.xy,lod)*w.x+duneSlopePair(uv+b.xy,lod)*w.y;
    // Keep major ridge breaks in the local mapped terrain. Avoid
    // transferring the sharpest foreign ridge edges as new crests.
    return residual*inversesqrt(1.+815.*dot(residual,residual));
}

vec2 rippleSlope(vec2 uv,float lod) {
    vec3 a,b;
    vec2 w=geologyBlend(vec3(uv,0.),1.81,a,b);
    vec2 x=textureLod(grassScan,vec3(uv+a.xy,2.),lod).rg-128./255.;
    vec2 y=textureLod(grassScan,vec3(uv+b.xy,2.),lod).rg-128./255.;
    return x*w.x+y*w.y;
}

// Gravity sorts sand into narrow chutes on unstable slopes. Project
// longitudinal distance in elevation, with the orthogonal horizontal
// axis dominant on each wall. Never rotate absolute XY by a local angle.
vec3 slipFace(vec3 p,vec3 macro,vec2 warp,float lod) {
    vec2 w=macro.xy*macro.xy;
    w*=w;
    w*=inversesqrt(max(1.e-6,dot(w,w)));
    vec2 q=(p.xy+warp)*(1./89.);
    float v=p.z*(1./257.);
    vec4 x=textureLod(geologyLayers,vec2(v,q.y),lod+3.45)-.5;
    vec4 y=textureLod(geologyLayers,vec2(v+.56,q.x),lod+3.45)-.5;
    return vec3(y.g*w.y,x.g*w.x,dot(w,vec2(x.b,y.b)));
}

Geology regionalSand(vec3 p,vec3 macro,vec3 V,float footprint,vec2 survey,vec2 cell,out vec2 gain){
    vec2 rb=survey*(255./256.)*vec2(.625,.3125);
    float green=dot(rb,vec2(.3559264,.9201833))-.00649912;
    vec3 surface=max(vec3(.006),vec3(rb.x,green,rb.y));
    float chroma=rb.y/max(.01,rb.x);
    float sand=1.-smoothstep(.20,.39,chroma);
    float stable=smoothstep(.845,.945,macro.z);
    float slipMask=sand*(1.-stable);
    float varnish=0.,sparkFade=0.,extraVar=0.;
    vec3 sparkDir=macro;
    vec3 n=macro;
    if(footprint<48.) {
        vec2 xy=p.xy-20480.;
        float nv=max(.075,dot(macro,V));
        float mpp=footprint*max(1.,.424264/nv);
        float lod=log2(max(.001,mpp));
        // A 512 m survey of metre-scale residual slopes. The same
        // samples carry a second chart of impact ripples in RG.
        vec2 field=duneRelief(xy*(1./512.),lod);
        vec2 slope=field*sand*(1.-smoothstep(24.,48.,footprint));
        // The encoded impact-ripple slope variance is 0.0168 at mip
        // zero, 0.0051 at mip three, and 0.00024 at mip four.
        extraVar=.0168*stable*sand*smoothstep(.014,.13,mpp);
#ifndef MIRRORED
        if(mpp<7. && slipMask>0.) {
            float u=slipMask*(1.-smoothstep(.6,7.,mpp));
            vec3 chute=slipFace(vec3(xy,p.z),macro,field*9.,lod);
            slope+=chute.xy*(.38*u);
            surface*=1.+.22*chute.z*u;
        }
        if(mpp<3.6) {
            // Fixed transport direction over many wind cycles. Local
            // lee slopes carry fewer coherent bedforms.
            const vec2 down=vec2(.38268343,.92387953);
            const vec2 across=vec2(-.92387953,.38268343);
            vec2 st=vec2(dot(xy,down),dot(xy,across));
            float windward=smoothstep(-.18,.25,-dot(macro.xy,down));
            float exposure=(.39+.61*windward)*stable*sand;
            if(exposure>0.) {
                // The offline bed evolves 14 cm impact ripples. Stretch
                // the transport frame for weaker, larger wind ridges.
                vec2 warped=st+field*8.;
                vec2 large=rippleSlope(warped/131.,lod+1.967);
                vec2 bed=.19*large*(1.-smoothstep(.72,3.6,mpp))*exposure;
                if(mpp<1.6) {
                    vec2 ridge=rippleSlope((warped+.69*large)/51.2,lod+3.09);
                    bed+=.41*ridge*(1.-smoothstep(.38,1.6,mpp))*exposure;
                    if(mpp<.21) {
                        vec2 impact=rippleSlope((st+.083*ridge)/5.12,lod+6.32);
                        bed+=impact*(1.-smoothstep(.045,.21,mpp))*stable*sand;
                    }
                }
                vec2 drift=(bed.x*down+bed.y*across)*(255./192.);
                slope+=drift;
                sparkFade=stable*sand*(1.-smoothstep(.14,1.6,mpp));
                vec3 facet=vec3(drift,0.);
                sparkDir=normalize(macro+facet-macro*dot(macro,facet));
            }
            if(mpp<1.6 && sand<1.) {
                float pan=smoothstep(.26,.46,chroma);
                float amount=(1.-sand)*(1.-smoothstep(.38,1.6,mpp));
                vec4 crust=grassField(xy*.25,lod+7.,3.);
                float value=max(.18,1.+crust.b*(255./96.));
                slope+=crust.rg*((255./128.)*amount/value);
                surface*=mix(1.,value,amount);
                // Between the sand and pale pans, resolve darker
                // varnished clasts from the existing loose stone field.
                if(pan<1.) {
                    vec4 clast=textureLod(geologyBlocks,(xy+field)/23.,lod+5.48)-.5;
                    float pavement=amount*(1.-pan);
                    slope+=clast.rg*(1.15*pavement);
                    surface*=1.+clast.b*pavement;
                    varnish=smoothstep(-.14,.11,clast.a)*pavement;
                }
            }
        }
#endif
        vec3 g=vec3(slope,0.);
        n=normalize(macro+g-macro*dot(macro,g));
    }
    float coastWet=runup(cell,p,macro,footprint,1.,0.,surface);
    float rough=mix(.56,.76,sand);
    gain=vec2(regionalDiffuse(n,V,rough),1.);
    // Varnished clasts retain a sharper lobe than dry sand and clay.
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
    float cliff=1.-smoothstep(.48,.91,abs(macro.z));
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
            w/=max(1.e-7,w.x+w.y);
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
            surface=mix(surface,prior,(1.-abs(macro.z))*amount*confidence);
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

Geology regionalTundra(vec3 p,vec3 macro,vec3 V,float footprint,vec2 survey,vec2 cell,out vec2 gain){
    // Late-summer NDSI separates ablation ice from the black outwash.
    // Preserve independent visible brightness across the tributaries.
    float index=(255.*survey.x-128.)/127.;
    float ice=clamp(-index,0.,1.);
    float moss=clamp(index,0.,1.);
    float light=max(.012,survey.y*survey.y);
    float firn=smoothstep(.28,.73,light);
    vec3 stoneColor=vec3(.060,.055,.047);
    vec3 vegetation=vec3(.055,.067,.028);
    vec3 glacier=mix(vec3(.25,.31,.35),vec3(.801,.823,.835),firn);
    vec3 rgb=mix(mix(stoneColor,vegetation,moss),glacier,ice);
    rgb*=light/dot(rgb,vec3(.2126,.7152,.0722));
    vec3 n=macro;
    vec3 sparkDir=macro;
    float dampStone=0.;
    float iceCrev=0.;
    vec2 qxy=p.xy-20480.;
    if(footprint<56. && ice<1.) {
        Rock rock=regionalBasalt(vec3(qxy,p.z),macro,58.,footprint);
        float u=1.-smoothstep(14.,56.,footprint);
        float exposed=(1.-ice)*(1.-.43*moss);
        vec3 g=rock.slope*(u*exposed);
        float ratio=mix(1.,clamp(rock.ratio,.25,2.1),u*exposed);
        dampStone=(1.-smoothstep(.31,.67,rock.relief))*(1.-ice)*(1.-moss)*u;
        rgb*=1.-.12*dampStone;
#ifndef MIRRORED
        if(footprint<2.2 && moss<1.) {
            float detail=exposed*(1.-smoothstep(.34,2.2,footprint));
            vec4 gravel=textureLod(geologyBlocks,(qxy+.15*rock.slope.xy)/19.,
                                    log2(max(.01,54.*footprint)))-.5;
            g.xy+=gravel.rg*(1.55*detail);
            ratio*=1.+1.06*gravel.b*detail;
        }
        if(footprint<.76 && moss>.01){
            float w=moss*(1.-smoothstep(.10,.76,footprint));
            vec4 field=grassField(qxy/2.5,log2(max(.01,204.8*footprint)),0.);
            float leaf=max(.18,1.+field.b*(255./96.));
            g+=vec3(field.rg*((255./128.)/leaf),0.)*w;
            ratio*=mix(1.,leaf,w);
        }
#endif
        rgb*=ratio;
        n=normalize(macro+g-macro*dot(macro,g));
    }
    if(ice>0. && footprint<36.) {
        // Estimate surface flow from two 160 m secants, independent of
        // individual ice blocks. Icefall's centreline has a grade near
        // 4 percent. Even small gradients can produce transverse cracks.
        const vec2 dx=vec2(8.,0.);
        vec2 fall=vec2(filteredElevation(heights,grid,cell-dx)-
                       filteredElevation(heights,grid,cell+dx),
                       filteredElevation(heights,grid,cell-dx.yx)-
                       filteredElevation(heights,grid,cell+dx.yx));
        float grade=length(fall);
        vec4 field=textureLod(geologyLayers,qxy/1473.,4.);
        vec2 pos=qxy+(field.ba-.5)*58.+(field.rg-.5)*9.;
        float exposure=clamp(.65+1.6*(field.b-.5)+.57*(field.a-.5),.18,1.);
        float strength=smoothstep(.9,5.5,grade)*(.82+.18*smoothstep(5.,29.,grade))*exposure;
        float stress=ice*strength*(1.-.81*firn)*(1.-smoothstep(15.,36.,footprint));
        vec3 slope=vec3(0.);
        if(stress>.005)
            iceCrev=iceFracture(vec3(pos,p.z),fall,footprint,stress,slope,rgb);
        float snow=ice*(.38+.62*firn)*smoothstep(.23,.82,macro.z);
        if(snow>.01)
            snowDrift(pos,footprint,snow,slope,rgb);
#ifndef MIRRORED
        // Fine fracture walls and dirty melt hollows on ablation ice.
        if(footprint<1.6) {
            vec4 flakes=textureLod(geologyBlocks,(qxy+.47*field.rg)/28.,
                                    log2(max(.01,36.*footprint)))-.5;
            float w=ice*(1.-.74*firn)*(1.-smoothstep(.18,1.6,footprint));
            slope.xy+=flakes.rg*(1.15*w);
            rgb*=1.+w*(.68*flakes.b+.22*flakes.a);
            vec3 facet=vec3(flakes.rg*.56,0.);
            sparkDir=normalize(macro+facet-macro*dot(macro,facet));
        }
#endif
        n=normalize(n+slope-macro*dot(macro,slope));
    }
    float coastWet=runup(cell,p,macro,footprint,(1.-.85*moss)*(1.-ice),1.,rgb);
    gain=vec2(regionalDiffuse(n,V,mix(.68,.27,ice)),1.);
    // Differentiate glossy blue ablation ice, sparkling firn, damp/coastal basalt stone,
    // and velvety matte tundra moss.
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
    return Geology(clamp(rgb,vec3(.005),vec3(.985)),n,ice*firn,moss,specular);
}

Geology regionalGeology(int region,vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,
                         vec2 cell,out vec2 response) {
    vec2 spectral=regionalSample(region,p.xy);
    if(region==DUNES)return regionalSand(p,macro,V,footprint,spectral,cell,response);
    if(region==CANYON)return regionalCanyon(p,macro,V,footprint,spectral,response);
    if(region==TUNDRA)return regionalTundra(p,macro,V,footprint,spectral,cell,response);
    vec2 xy=mod(p.xy,40960.)-20480.;
    float index=spectral.x;
    // The survey observed July foliage. Resolve species and substrate
    // inside its 20 m samples without repainting entire slopes at random.
    float nv=max(.18,dot(macro,V));
    // pasture() already projects grazing cones. Recover the minor axis
    // first so we do not apply the same foreshortening twice.
    float minor=footprint*sqrt(nv);
#ifndef MIRRORED
    float axial=clamp(-dot(V,lens.forward.xyz),.5,1.);
    float factor=axial*sqrt(axial);
    minor*=factor;
    footprint*=factor;
#endif
    float scale=spectral.y*(255./128.);
    float growth=smoothstep(.57,.91,index);
    float hollow=smoothstep(.04,.23,.5-shape.a);
    float steep=1.-smoothstep(.59,.91,macro.z);
    float cover=(1.-steep)*smoothstep(.29,.70,index)*smoothstep(.48,2.1,p.z);
    vec3 n=macro,color=vec3(0.);
    response=vec2(1.);
    float moorWet=0.;
    if(cover>0.) {
        Pasture meadow=pasture(p,macro,V,minor,growth,hollow);
        // The 50 cm Scottish terrain/vegetation residual separates
        // short-cropped ground from raised tussocks and eroded channels.
        // Transfer these moments to the 1–30 m scales inside the survey.
        const mat2 frame=mat2(.8,.6,-.6,.8);
        float lod=log2(max(.01,.84*footprint));
        vec4 tuft=grassField((frame*xy)/610.,lod,1.);
        float leaf=tuft.a*(255./48.);
        float height=tuft.b*(255./24.);
        float detail=1.-smoothstep(4.,24.,footprint);
        float brush=clamp(.47+detail*(.73*leaf+.36*height),0.,1.);
        // Prefer blanket peat on low-vigour, dark plateau pixels. Exposed
        // shoulders carry short heath and wet runnels stay green.
        float bench=smoothstep(.78,.97,macro.z)*smoothstep(75.,255.,p.z);
        float peat=bench*(1.-smoothstep(.69,.84,index))
                  *(1.-smoothstep(.79,1.08,scale))*(1.-brush);
        float heath=smoothstep(38.,167.,p.z)*(1.-growth)*(1.-.85*hollow);
        float rush=hollow*smoothstep(.49,.81,index);
        moorWet=.46*rush+.49*peat;
        // Erode turf on weathered slope breaks where the substrate is
        // already close to the surface. The rank, not absolute elevation,
        // picks out the breaks inside a mixed cell.
        float shelf=smoothstep(.45,.64,shape.a)*steep;
        cover*=1.-shelf*(1.-brush);
        vec3 base=meadow.albedo;
        base=mix(base,meadow.ratio*vec3(.050,.046,.017),heath*(.33+.52*brush));
        base=mix(base,meadow.ratio*vec3(.040,.059,.011),rush*(.33+.52*brush));
        base=mix(base,meadow.ratio*vec3(.019,.016,.009),peat);
        color=base*scale*clamp(1.+detail*(.34*height+.075*leaf),.50,1.53);
        vec3 slope=vec3(transpose(frame)*tuft.rg,0.)*(1.9*detail);
        n=normalize(meadow.normal+slope-macro*dot(macro,slope));
        response=mix(vec2(1.),vec2(meadow.direct,meadow.sky),cover);
    }

    if(cover<1.) {
        // Flood-basalt steps dip gently west. Fracture spacing and
        // weathering vary through the lava pile. Use joint relief on the
        // vertical plane so ledges survive even on head-on cliffs.
        float bed=p.z-.04*xy.x;
        Rock mineral=regionalBasalt(vec3(xy,bed*.52),macro,74.,footprint);
        vec3 slope=mineral.slope*vec3(1.3,1.3,.68);
        vec3 rock=mix(vec3(.033,.035,.034),vec3(.065,.060,.050),mineral.relief);
        rock*=clamp(mineral.ratio,.18,2.4)*(1.-.31*hollow);
        if(footprint<19.) {
            vec2 wall=vec2(dot(xy,vec2(.31,.951)),bed*1.6);
            vec4 joint=textureLod(geologyLayers,wall/247.,
                                   log2(max(.01,5.3*footprint)))-.5;
            float face=steep*(1.-smoothstep(6.,19.,footprint));
            slope+=vec3(.31*joint.r,.951*joint.r,joint.g)*(2.2*face);
            rock*=clamp(1.+face*(1.45*joint.b+.37*joint.a),.32,1.65);
#ifndef MIRRORED
            if(footprint<2.1) {
                vec4 chip=textureLod(geologyBlocks,(xy+mineral.slope.xy*.09)/24.,
                                      log2(max(.01,43.*footprint)))-.5;
                float rubble=(1.-steep)*(1.-smoothstep(.22,2.1,footprint));
                slope.xy+=chip.rg*(1.6*rubble);
                rock*=1.+1.19*chip.b*rubble;
            }
#endif
        }
        vec3 rockN=normalize(macro+slope-macro*dot(macro,slope));
        n=normalize(mix(rockN,n,cover));
        color=mix(rock,color,cover);
    }
    float coastWet=runup(cell,p,macro,footprint,1.-.85*cover,1.,color);

    // Wet Skye basalt & coastal splash collar catch crisp glossy dielectric sheen;
    // damp peat/sphagnum flushes show subtle damp glint against matte highland heather.
    float wetRock=max(hollow*(1.-cover),coastWet);
    float F0=mix(mix(.042,mix(.024,.020,coastWet),wetRock),.024,cover);
    float alpha=mix(mix(.50,mix(.22,.14,coastWet),wetRock),mix(.78,.36,moorWet),cover);
    float glint=mix(.08*(1.-cover),.15,coastWet);
    float gAlpha=mix(.08,.06,coastWet);
    float specular=geologySurfaceShine(n,V,sun.xyz,n,footprint,F0,alpha,glint,gAlpha)
                  *mix(1.,mix(.14,.42,moorWet),cover*(1.-coastWet));
    return Geology(clamp(color,vec3(.006),vec3(.96)),n,0.,cover,specular);
}
