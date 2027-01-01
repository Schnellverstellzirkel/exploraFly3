#ifndef FLY_GEOLOGY_MASKS
#define FLY_GEOLOGY_MASKS

#include "fracture_axes.glsl"

// Long grooves follow the two families' intersection. Fit the transverse
// axis to both the exposed joint and the surveyed roughness direction.
// The projections share an orthonormal frame. See research/geology/contours.md.
const vec3 geologyStrike=normalize(cross(slipU,slipV));
const vec3 surveySide=normalize(cross(vec3(-.611,.715,.34),geologyStrike));
const vec3 geologySide=normalize(normalize(slipU)+surveySide);
const vec3 geologyAxis=cross(geologyStrike,geologySide);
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

// A 10 m nadir sample cannot decide which face carries the plants.
// Project the standing crop onto rootable ground. Subtract the part of
// the green return that an adjacent canopy can contribute over a wall.
// The shelter estimate comes from the signed landform, before texturing.
float rootedGround(vec4 survey,float up,float landform) {
    float green=geologyGreen(survey.r);
    // Resolve the mean positive projection of the finer surface onto
    // gravity. A rock wall retains occasional upward-facing folia.
    float ledge=up+.18*(.5-landform)*(1.-up*up);
    float soil=.5*(ledge+sqrt(ledge*ledge+.018*max(0.,1.-up*up)));
    float woody=survey.b*(1.-smoothstep(.22,.74,up));
    float support=min(1.,soil*(1.+.21*smoothstep(.28,.92,up)));
    return green*support*(1.-.53*woody)*smoothstep(-.16,0.,up);
}

// The root lives on a soil pocket. Growth spills into unoccupied
// neighbouring area and tapers toward both grassland and bare walls.
float heathBelt(float up) {
    return smoothstep(.22,.62,up)*(1.-smoothstep(.76,.97,up));
}

float heathExtent(float roots,float growth,float belt) {
    return roots+.96*growth*belt*roots*(1.-roots);
}

void heathBed(float height,float fill,inout float deposit,inout float rise) {
    deposit=mix(deposit,.5-.62*(height-.49),fill);
    rise*=1.-fill;
}

// On a flat slab the 177 m bed has mean .5 and RMS .126 after removal
// of the mean. Compare relative elevation in that bed and local tilt to
// a uniformly ranked area. Lower surfaces and upward returns fill first.
float occupancyRank(float deposit,float vertical,float landform) {
    float r=deposit-.5-.183*vertical+.064*(landform-.5);
    float s=.252+.068*min(1.,abs(vertical));
    return smoothstep(-s,s,r);
}

// Convolve a binary order statistic with a compact symmetric filter.
// Mirror its tails around both ends of [0,1] so integrating over a
// uniform rank always recovers exactly the incoming fraction. Without
// this step even an entirely bare face acquires a thin strip of grass.
float rankCover(float fraction,float rank,float width) {
    float edge=fraction-rank;
    float tails=fraction+rank;
    return clamp(smoothstep(-width,width,edge)
               +smoothstep(-width,width,tails-2.)
               -smoothstep(-width,width,-tails),0.,1.);
}

float vegetationCover(float fraction,float deposit,float vertical,float landform,float footprint) {
    float rank=occupancyRank(deposit,vertical,landform);
    float edge=.048+.27*smoothstep(.12,2.4,footprint);
    float local=rankCover(fraction,rank,edge);
    return mix(local,fraction,smoothstep(.85,7.,footprint));
}

// Green growth can be a short rooted mat between mineral facets or a
// standing grass layer. Only the latter delegates light to the grass BSDF.
float standingGrass(float up,float h) {
    return smoothstep(.49,.88,up)*(1.-smoothstep(490.,960.,h));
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
// Read the warp, both phases of the dominant projection and the field
// shared with visible stand lighting. A wider margin allows for the
// omitted fine-scale terms. Return snow, plant support and sqrt height
// in metres^0.5. Exclude snow when placing stems.
#if defined(SHORE_PLACE) || defined(TUFT_PLACEMENT)
vec3 geologyPlacement(sampler2D strata,vec3 p,vec3 macro,vec4 shape,vec4 survey) {
    vec3 q=p*geologyFrame;
    vec3 N=macro*geologyFrame;
    vec4 drift;
    vec3 deform=geologyDeform(strata,q,drift);
    vec3 bed=(q*geologyFrequency+deform*68.)/177.;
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
    float F=rootedGround(survey,macro.z,shape.a);
    float rise=vertical;
    float deposit=chip.a;
    float belt=heathBelt(macro.z);
    float growth=geologyGreen(survey.r);
    float vigor=belt*smoothstep(.22,.62,survey.r);
    F=heathExtent(F,growth,belt);
    vec4 heath=heathField(p.xy+deform.xy*27.,.125);
    heathBed(heath.a,.76*growth*vigor,deposit,rise);
    float plants=rankCover(F,occupancyRank(deposit,rise,shape.a),.21);
    float fraction=geologySurvival(p.z,survey);
    float edge=geologyMargin(fraction,chip.a,vertical,macro,shape.a);
    return vec3(smoothstep(-.13,.13,edge),plants,heath.a);
}
#endif

#endif
