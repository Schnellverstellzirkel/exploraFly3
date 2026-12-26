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

Rock foliation(vec3 q,vec3 N,float lod,float threshold,float rate) {
    // One slanted family of phase transitions crosses every principal
    // repeat axis. Adjacent spans agree exactly at their shared boundary.
    float pos=dot(q,vec3(1.,-.791,.659))*rate;
    int i=int(floor(pos));
    vec3 from=geologyPhase(i), to=geologyPhase(i+1);
    float w=smoothstep(.02,.98,fract(pos));
    vec2 weight=normalize(vec2(1.-w,w));
    vec3 a=N*N;
    a.z=max(0.,a.z-threshold);
    a*=a;
    a*=inversesqrt(max(1.e-6,dot(a,a)));
    vec4 x=geologyTap(q.yz,lod,from.yz,to.yz,weight);
    vec4 y=geologyTap(q.xz+vec2(.73,0),lod,from.xz,to.xz,weight);
    vec4 z=geologyTap(q.xy,lod,from.xy,to.xy,weight);
    vec3 grad=vec3(0.,x.rg-.5)*a.x + vec3(y.r-.5,0.,y.g-.5)*a.y
             +vec3(z.rg-.5,0.)*a.z;
    vec2 sampleBA=x.ba*a.x+y.ba*a.y+z.ba*a.z;
    sampleBA-=vec2(.492,.5)*(dot(a,vec3(1))-1.);
    float ratio=sampleBA.x*(255./128.);
    return Rock(grad*2.,ratio*ratio,sampleBA.y);
}

#include "geology_specular.glsl"

Geology geology(vec3 p,vec3 macro,vec4 shape,vec3 V,float footprint,vec4 survey) {
    // Common dip axis, constrained by the 1 m residual gradients. Its
    // orthogonal complement defines the local strike and second joint set.
    const vec3 axis=normalize(vec3(-0.611,0.715,0.34));
    const vec3 side=normalize(cross(axis,vec3(1.,0.,0.)));
    const vec3 strike=cross(side,axis);
    const mat3 R=mat3(strike,side,axis);
    vec3 q=p*R;
    vec3 N=macro*R;
    // Recover the long axis of the projected ray cone from the
    // area-equivalent width. Limit grazing amplification at silhouettes.
    float cosine=max(.12,dot(macro,V));
    float minorRadius=footprint*sqrt(max(.18,cosine));
    float cone=minorRadius/cosine;
    const vec3 frequency=vec3(1.,.87,1.);
    vec3 bed=q*frequency;
    const float span=177.;
    float filtered=mix(footprint,cone,.66);
    float lod=log2(max(.01,1024.*filtered/span))+0.31;
    vec4 drift=textureLod(geologyLayers,(q.xy+vec2(.43,-.29)*q.z)/2387.,5.2);
    vec3 deform=(vec3(drift.rg,drift.a)-.5)*vec3(2.,1.4,1.);
    bed+=deform*68.0;
    Rock facies=foliation(bed/span,N,lod,0.2,2.0);
    float rockiness=1.-smoothstep(.72,.98,macro.z);
    vec3 grad=R*(frequency*facies.slope);
    float ratio=facies.ratio;
    float deposit=facies.relief;
    vec3 spark=vec3(0.);
#ifndef MIRRORED
    if(footprint<4.) {
        vec3 r=vec3(-p.y,p.x,p.z)+deform*.5+facies.relief*.37;
        Rock small=sampleRock(r,macro.yxz,22.0,footprint,false);
        float closeup=1.-smoothstep(.3,4.,footprint);
        spark=vec3(small.slope.y,-small.slope.x,small.slope.z);
        grad+=spark*0.55*closeup;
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
        loose*=1.-smoothstep(.5,4.,footprint);
        float nearView=1.-smoothstep(.08,1.3,footprint);
        grad=mix(grad,vec3(a.rg*2.-1.,0.),loose*(.71+.20*nearView));
        deposit+=.71*loose*(a.a-.5);
        float mixAmount=loose*0.87;
        ratio*=mix(1.,flake*flake,mixAmount);
        ratio=mix(ratio,flake*flake,mixAmount*nearView*.90);
    }
#endif
    // A tangent surface gradient keeps the perturbation on the same
    // hemisphere as the terrain, even when projections change weight.
    float gscale=0.97*rockiness+0.4;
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
    float contrast=.99*mix(1.,.64,coverage);
    contrast*=mix(1.,0.42,smoothstep(.65,4.,footprint));
    float deltaValue=contrast*(sqrt(max(.0,ratio))-1.);
    float modulation=1.+deltaValue/(1.+(.16+.48*max(0.,deltaValue))*abs(deltaValue));
    color=clamp(color*modulation*modulation,vec3(.008),vec3(.70));
    float ao=mix(.91746,1.14804,smoothstep(.13,.79,shape.a));
    color*=ao;
    color*=1.+.68*(n.z-macro.z)/(1.+macro.z);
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
        float bias=.55*(.5-deposit)+.07*dnormal.z+driftMass;
        float width=min(.42,.045+.055*footprint);
        float edge=fraction-.5+4.*fraction*(1.-fraction)*bias;
        snow=smoothstep(-width,width,edge);
        snow=mix(snow,fraction,smoothstep(2.,15.,footprint));
        float rim=(1.-smoothstep(.0,min(.47,.16+width),abs(edge)))*0.63;
        color*=1.-.49*rim;
        n=normalize(mix(n,macro,snow*.82));
        // Bright July spectra with little vegetation suggest persistent ice.
        // The steeper faces expose bluer ice below the snow and firn.
        float permanent=smoothstep(.74,.97,survey.a)*(1.-smoothstep(.01,.19,survey.r));
        float blueIce=permanent*(1.-smoothstep(.39,.79,macro.z));
        float pore=smoothstep(.22,.82,deposit);
        vec3 grain=mix(vec3(.857,.898,.92),vec3(.921,.945,.96),pore);
        grain=mix(grain,vec3(.381,.574,.653)*(.79+.31*pore),blueIce);
        color=mix(color,grain,snow);
        wet=max(blueIce,rim*(1.-snow));
    }
    color=clamp(color,vec3(.008),vec3(.96));
    vec3 glitter=normalize(n+spark*.69);
    float specular=geologyShine(n,V,sun.xyz,glitter,footprint,wet,snow,coverage*(1.-snow));
    return Geology(color,n,snow,coverage,specular);
}
