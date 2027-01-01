#ifndef FLY_GEOLOGY_MASKS
#define FLY_GEOLOGY_MASKS

// Common dip axis, constrained by the 1 m residual gradients. Its
// orthogonal complement defines the local strike and second joint set.
const vec3 geologyAxis=normalize(vec3(-0.611,0.715,0.34));
const vec3 geologySide=normalize(cross(geologyAxis,vec3(1.,0.,0.)));
const vec3 geologyStrike=cross(geologySide,geologyAxis);
const mat3 geologyFrame=mat3(geologyStrike,geologySide,geologyAxis);
const vec3 geologyFrequency=vec3(1.,.87,1.);

// Blend two overlapping phases around their common mean. L2-normalised
// weights approximately preserve variance through transitions.
vec4 geologyTap(sampler2D source,vec2 q,float lod,vec2 a,vec2 b,vec2 w) {
    const vec4 mean=vec4(.5,.5,.49,.5);
    vec4 x=textureLod(source,q+a,lod);
    vec4 y=textureLod(source,q+b,lod);
    return mean+(x-mean)*w.x+(y-mean)*w.y;
}

// PCG RXS-M-XS output. Split into three 10-bit offsets on the 1024² tile.
vec3 geologyPhase(int seed) {
    uint h=uint(seed)*747796405u+2891336453u;
    h=((h>>((h>>28u)+4u))^h)*277803737u;
    h^=h>>22u;
    return vec3(uvec3(h,h>>10u,h>>20u)&1023u)*(1./1024.);
}

vec2 geologyBlend(vec3 q,float rate,out vec3 from,out vec3 to) {
    float pos=dot(q,vec3(1.,-.791,.659))*rate;
    int i=int(floor(pos));
    from=geologyPhase(i);
    to=geologyPhase(i+1);
    float w=smoothstep(.02,.98,fract(pos));
    return normalize(vec2(1.-w,w));
}

vec3 geologyDeform(sampler2D source,vec3 q,out vec4 drift) {
    drift=textureLod(source,(q.xy+vec2(.43,-.29)*q.z)/2387.,5.2);
    return (vec3(drift.rg,drift.a)-.5)*vec3(2.,1.4,1.);
}

float geologyGreen(float ndvi) {
    float F=clamp((ndvi-.08)/.76,0.,1.);
    return F*mix(1.,F,.34);
}

float geologyOccupant(float deposit,float vertical,float relief) {
    float rank=deposit-.5-.21*vertical+.06*(relief-.5);
    return smoothstep(-.26,.26,rank);
}

float geologySurvival(float elevation,vec4 survey) {
    // June 8 to July 1 depletion, fitted to the packed survey. Altitude
    // saturates in the valleys where sheltered deposits can still persist.
    // Keep the June footprint as the upper bound. See research/uplands.
    float score=-.45+.00048*(clamp(elevation,1000.,1600.)-1000.)
                    +6.18*max(survey.g-.65,0.)-11.19*min(survey.r,.18)
                    +1.76*(survey.a-.5)+7.89*max(survey.a-.85,0.);
    float retention=1./(1.+exp2(-1.4427*score));
    return survey.g*mix(1.,retention,.23);
}

float geologyMargin(float fraction,float deposit,float vertical,vec3 macro,float relief) {
    float driftMass=.08*macro.y+.08*(.5-relief)-.1*(1.-macro.z);
    float bias=.67*(.5-deposit)+.09*vertical+driftMass;
    return fraction-.5+4.*fraction*(1.-fraction)*bias;
}

// Estimate snow and sheltered plant cover for a fixed point on the ground.
// Three texture reads give the warp and both phases of the strongest
// projection. A wider margin allows for the omitted fine-scale terms.
// The two outputs are independent. Exclude snow when placing shrubs.
vec2 geologyPlacement(sampler2D strata,vec3 p,vec3 macro,vec4 shape,vec4 survey) {
    vec3 q=p*geologyFrame;
    vec3 N=macro*geologyFrame;
    vec4 drift;
    vec3 bed=(q*geologyFrequency+geologyDeform(strata,q,drift)*68.)/177.;
    vec3 from,to;
    vec2 w=geologyBlend(bed,2.,from,to);
    vec3 a=N*N;
    a.z-=.2;
    bool x=a.x>max(a.y,a.z);
    bool y=!x && a.y>a.z;
    vec2 uv=x?bed.yz:y?bed.xz+vec2(.73,0.):bed.xy;
    vec2 left=x?from.yz:y?from.xz:from.xy;
    vec2 right=x?to.yz:y?to.xz:to.xy;
    vec4 chip=geologyTap(strata,uv,0.,left,right,w);
    vec2 slope=chip.rg*2.-1.;
    vec3 g=x?vec3(0.,slope):y?vec3(slope.x,0.,slope.y):vec3(slope,0.);
    g=geologyFrame*(geologyFrequency*g);
    float scale=.75*(1.-smoothstep(.72,.98,macro.z))+.64;
    float vertical=(g.z-macro.z*dot(macro,g))*scale;
    float F=geologyGreen(survey.r);
    float occupant=geologyOccupant(chip.a,vertical,shape.a);
    float plants=mix(F,smoothstep(-.21,.21,F-occupant),3.56*F*(1.-F));
    float fraction=geologySurvival(p.z,survey);
    float edge=geologyMargin(fraction,chip.a,vertical,macro,shape.a);
    return vec2(smoothstep(-.13,.13,edge),plants);
}

#endif
