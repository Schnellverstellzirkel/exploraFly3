#ifndef EXPLORA_STEM
#define EXPLORA_STEM
// Same 1/512 m bin centres and spare bits as PackedCrown.
uint stemXY(uint site){return (site&0xffe0ffe0u)|0x00100010u;}
uint stemKind(uint site){return site&3u;}
uint stemSeed(uint xy){
    uint z=xy*0x7feb352du;
    z^=z>>16;
    z*=0x846ca68bu;
    return z^(z>>16);
}
float stemVariantRadius(float extent,uint variant){
    return extent*(.052-.0032*float(variant));
}
float stemRadius(float extent,uint seed){
    return stemVariantRadius(extent,(seed>>12)&3u);
}
// A birch carries brown juvenile bark at its thin extremities. The
// trunk builder tapers the radius by sqrt(1-z) above the root flare.
// The measured limb/stem green reflectance ratio is .0916/.4066.
float stemBark(uint kind,float radius,float relativeHeight){
    if(kind!=2u)return 1.;
    float r2=radius*radius*(1.-max(relativeHeight,0.));
    return mix(.225,1.,smoothstep(.030*.030,.095*.095,r2));
}
// Gain fits in [0, 8/3] for both packed transmission and resolved shoots.
const float stemScale=.375;
vec3 stemGain(uint site,uint seed,uint kind){
    float brightness=.625+float((site>>16)&15u)*.0625;
    float pigment=.125*(float((site>>2)&3u)-1.);
    // Residual colour variance across mixed canopies. Keep this cohort
    // independent of tree orientation and geometry variant.
    float sampleTint=float((seed>>5)&31u)*(2./31.)-1.;
    float age=float(seed>>27u)*(2./31.)-1.;
    pigment+=.23*sampleTint;
    vec3 gain=1.+pigment*vec3(-.72,.24,-.58);
    gain*=1.+age*(kind==2u?vec3(.124,.18,.086):vec3(.029,.08,.04));
    // Probability of another scatter p*(R+T) per species and channel.
    // Pigment scales the single-event albedo. The survey brightness
    // includes stand structure and only scales the emerging radiance.
    vec3 returned=kind==2u?vec3(.110616,.137817,.049627)
                 :kind==1u?vec3(.111294,.134661,.061847)
                          :vec3(.109886,.143786,.060173);
    return brightness*gain/(1.-returned*gain);
}
#endif
