#ifndef FLY_ABRASION_GLSL
#define FLY_ABRASION_GLSL

// Axial moments of the grooves inside the ray footprint (see GlassWear).
// q is the change in propagation direction projected onto the two surface
// tangents. The eye and the light can move independently of the marks.
struct Abrasion {
    float area;
    float glint;
    float dust;
};

Abrasion abrasion(sampler2D sheet,vec2 metres,float footprint,vec2 q) {
    const float pitch=.0006;
    float lod=log2(max(1.,footprint/pitch));
    // Adjacent levels store densities at gain g and 2g, up to 32.
    // Ask the sampler for t/(2-t), then divide by g/(1-t/2).
    // This decodes both levels with one trilinear fetch.
    float b=min(5.,lod), t=fract(b);
    float scale=(1.-.5*t)*exp2(-floor(b));
    float sampleLod=lod-t+t/(2.-t);
    vec4 ink=textureLod(sheet,metres/(pitch*vec2(2048.,1024.)),sampleLod);
    float area=ink.r*.125;
    vec2 moment=(ink.gb*255.-128.)*(1./1016.);
    // The aligned population follows a narrow groove lobe. Crossings
    // and subpixel orientations use its exact azimuthal average.
    float length2=dot(q,q);
    float norm=length(moment);
    vec2 twice=vec2(q.x*q.x-q.y*q.y,2.*q.x*q.y);
    float aligned=clamp(dot(twice,moment)/max(1e-12,length2*norm),-1.,1.);
    float k=78.*length2/(length2+.001);
    float directed=min(area,norm);
    float glint=directed/(1.+.5*k*(1.+aligned))+(area-directed)*inversesqrt(1.+k);
    return Abrasion(scale*area,scale*glint,scale*(255./768.)*ink.a);
}
#endif
