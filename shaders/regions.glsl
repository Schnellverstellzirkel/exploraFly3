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

Geology regionalSand(vec3 p,vec3 macro,vec3 V,float footprint,vec2 survey,out vec2 gain){
    vec2 rb=survey*(255./256.)*vec2(.625,.3125);
    float green=dot(rb,vec2(.3559264,.9201833))-.00649912;
    vec3 surface=max(vec3(.006),vec3(rb.x,green,rb.y));
    float sand=1.-smoothstep(.20,.39,rb.y/max(.01,rb.x));
    vec3 n=macro;
    if(footprint<48.) {
        vec2 xy=mod(p.xy,40960.)-20480.;
        float nv=max(.05,dot(macro,V));
        float mpp=footprint*max(1.,.424264/nv);
        float lod=log2(max(.0001,mpp));
        // Measured residual relief on metre-scale dune slopes.
        vec2 perturb=grassField(xy*(1./512.),lod,2.).ba*(255./192.);
        float stable=smoothstep(.845,.945,macro.z);
        perturb*=stable*sand*(1.-smoothstep(24.,48.,footprint));
#ifndef MIRRORED
        if(footprint<1.6){
            // SSW transport over many wind cycles. Changing the instantaneous
            // gust direction must never rotate a bedform anchored in the ground.
            const vec2 down=vec2(.38268343,.92387953);
            const vec2 across=vec2(-.92387953,.38268343);
            vec2 st=vec2(dot(xy,down),dot(xy,across));
            vec2 ridges=grassField(st*(1./51.2),lod+3.3219281,2.).rg;
            float windward=smoothstep(-.05,.25,-dot(macro.xy,down));
            vec2 slope=.24*windward*ridges*(1.-smoothstep(.45,1.6,footprint));
            if(footprint<.16){
                vec2 impacts=grassField(st*(1./5.12),lod+6.6438562,2.).rg;
                slope+=impacts*(1.-smoothstep(.045,.16,footprint));
            }
            // Unstable moving slip faces support fewer coherent ripples.
            perturb+=(slope.x*down+slope.y*across)*((255./192.)*stable*sand);
            if(sand<1.) {
                vec4 crust=grassField(xy*.25,lod+7.,3.);
                float exposure=(1.-sand)*(1.-smoothstep(.8,1.6,footprint));
                float value=max(.18,1.+crust.b*(255./96.));
                perturb+=crust.rg*((255./128.)*exposure/value);
                surface*=mix(1.,value,exposure);
            }
        }
#endif
        vec3 g=vec3(perturb,0.);
        n=normalize(macro+g-macro*dot(macro,g));
    }
    gain=vec2(regionalDiffuse(n,V,mix(.45,.73,sand)),1.);
    return Geology(surface,n,0.,0.,0.);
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
        surface*=mix(1.,clamp(r.ratio,.27,2.),(.45+.55*cliff)*weight);
        n=normalize(macro+g-macro*dot(macro,g));
    }
    gain=vec2(regionalDiffuse(n,V,.6),1.);
    return Geology(surface,n,0.,0.,0.);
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
    vec3 glacier=mix(vec3(.215,.261,.290),vec3(.801,.823,.835),firn);
    vec3 rgb=mix(mix(stoneColor,vegetation,moss),glacier,ice);
    rgb*=light/dot(rgb,vec3(.2126,.7152,.0722));
    vec3 n=macro;
    if(footprint<56.){
        vec3 q=vec3(p.xy-20480.,p.z);
        Rock rock=regionalBasalt(q,macro,58.,footprint);
        float u=1.-smoothstep(14.,56.,footprint);
        float exposed=1.-.71*ice-.43*moss;
        vec3 g=rock.slope*(u*exposed);
        float ratio=mix(1.,clamp(rock.ratio,.25,2.1),u*exposed);
#ifndef MIRRORED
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
    gain=vec2(regionalDiffuse(n,V,mix(.68,.27,ice)),1.);
    return Geology(min(rgb,vec3(.985)),n,ice*firn,moss,0.);
}

Geology regionalGeology(int region,vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,
                         out vec2 response) {
    vec2 spectral=regionalSample(region,p.xy);
    if(region==DUNES)return regionalSand(p,macro,V,footprint,spectral,response);
    if(region==CANYON)return regionalCanyon(p,macro,V,footprint,spectral,response);
    if(region==TUNDRA)return regionalTundra(p,macro,V,footprint,spectral,response);
    float index=spectral.x;
    float growth=smoothstep(.57,.93,index);
    float water=smoothstep(-.05,.20,.5-shape.a);
    Pasture meadow=pasture(p,macro,V,footprint,growth,water);
    float grade=smoothstep(.48,.89,macro.z);
    float cover=grade*smoothstep(.25,.68,index);
    response=mix(vec2(1.),vec2(meadow.direct,meadow.sky),cover);
    vec3 n=meadow.normal;
    vec3 color=meadow.albedo*(spectral.y*(255./128.));
    if(cover<1.) {
        // Successive flood basalts, 24 flows over ~300 m, dip west.
        // Bedding, weathered seams and gravity all remain in island metres.
        vec2 xy=mod(p.xy,40960.)-20480.;
        float bed=p.z-.04*xy.x;
        Rock mineral=regionalBasalt(vec3(xy,bed*.52),macro,74.,footprint);
        vec3 g=mineral.slope*vec3(1.3,1.3,.68);
        vec3 rockN=normalize(macro+g-macro*dot(macro,g));
        float thickness=12.5;
        float age=bed/thickness+mineral.relief-.5;
        float cracks=abs(fract(age)-.5);
        float strata=(.22-smoothstep(.035,.18,cracks)*.22)*(1.-smoothstep(.8,5.,footprint));
        vec3 rock=mix(vec3(.045,.044,.040),vec3(.074,.067,.053),mineral.relief);
        rock*=clamp(mineral.ratio,.18,2.4)*(1.-strata)*(1.-.24*water);
        n=normalize(mix(rockN,n,cover));
        color=mix(rock,color,cover);
    }
    return Geology(color,n,0.,cover,0.);
}
