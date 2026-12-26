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
        vec3 g=r.slope*mix(.4,1.4,cliff)*weight;
        surface*=mix(1.,clamp(r.ratio,.27,2.),(.34+.66*cliff)*weight);
        n=normalize(macro+g-macro*dot(macro,g));
    }
    gain=vec2(regionalDiffuse(n,V,.6),1.);
    return Geology(surface,n,0.,0.,0.);
}

Geology regionalGeology(int region,vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,
                         out vec2 response) {
    vec2 spectral=regionalSample(region,p.xy);
    if(region==DUNES)return regionalSand(p,macro,V,footprint,spectral,response);
    if(region==CANYON)return regionalCanyon(p,macro,V,footprint,spectral,response);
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
        Rock mineral=sampleRock(vec3(xy,bed*.52),macro,74.,footprint,false);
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
