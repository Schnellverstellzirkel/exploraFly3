// The eye is split into integer and fractional coordinates of an
// equilateral lattice. Rotate each band independently as in spectrum.cpp.
// Three phase-shifted FFT samples share a direction of propagation.
struct WavePatch {
    vec2 uv0, uv1, uv2;
    vec3 b, w;
    float invNorm, scale;
};

vec2 waveOffset(uint state) {
    uint word=((state>>((state>>28u)+4u))^state)*277803737u;
    word=(word>>22u)^word;
    return vec2(uvec2(word&65535u,word>>16u))*(1./65536.)+.5/128.;
}

WavePatch wavePatch(int i,vec2 offset) {
    const float span=.75; // water::patchSpan
    vec4 band=waterBands[i],eye=waterPhase[i];
    mat2 orientation=mat2(band.xy,vec2(-band.y,band.x));
    vec2 d=transpose(orientation)*offset*(band.z/span);
    vec2 q=vec2(d.x-d.y*.57735026919,d.y*1.15470053838)+eye.xy;
    vec2 r=fract(q);
    bool top=r.x+r.y>1.;
    if(top) r=1.-r;
    uint step=top?0xffffffffu:1u;
    uvec2 cell=uvec2(ivec2(eye.zw+floor(q)))+(top?1u:0u);
    uint seed=cell.x*0x9e3779b9u+cell.y*0x85ebca77u+uint(i)*0xc2b2ae3du;
    float edge=top?-span:span;
    vec2 uv=edge*vec2(r.x+.5*r.y,.86602540378*r.y);
    // L2 normalization preserves the variance of independent phases. At an
    // edge the 3/2 term makes the normal derivative parallel to v. It drops
    // out after normalization, so both height and slope join continuously.
    vec3 b=vec3(1.-r.x-r.y,r);
    vec3 v=b*(b*b+1.5*b.x*b.y*b.z);
    float k=inversesqrt(dot(v,v));
    return WavePatch(uv+waveOffset(seed),
                     uv-edge*vec2(1.,0.)+waveOffset(seed+step*0x9e3779b9u),
                     uv-edge*vec2(.5,.86602540378)+waveOffset(seed+step*0x85ebca77u),
                     b,v*k,k,band.z/edge);
}

float waveHeight(sampler2DArray sea,int i,vec2 p,float lod) {
    WavePatch a=wavePatch(i,p);
    vec3 h=vec3(textureLod(sea,vec3(a.uv0,i),lod).x,
                textureLod(sea,vec3(a.uv1,i),lod).x,
                textureLod(sea,vec3(a.uv2,i),lod).x);
    return dot(a.w,h);
}
vec4 waveMoments(float shift,float logSpeed,bool slopes) {
    float x=clamp(min(60.+min(2.5*shift,3.5*shift),114.+8.*shift),0.,63.);
    float y=clamp(min(20.25+7.5*logSpeed,19.5+3.*logSpeed),0.,23.)+(slopes?120.:96.);
    return textureLod(waterOptics,(vec2(x,y)+.5)/vec2(64.,waterRows),0.);
}

vec4 windHistory(vec2 cell) {
    vec2 p=relativeXY(grid,cell);
    float d=dot(p,p);
    if(d>=3900.*3900.)return vec4(0.);
    // The sample origin is fixed in world coordinates. Moving the clip
    // window by a whole number of cells never shifts the footprint.
    vec2 centre=grid.anchor.xy*grid.eye.w;
    vec2 q=p+grid.eye.xy+(centre-floor((centre+32.)/64.)*64.);
    vec4 lo=vec4(0.),md=vec4(0.);
    if(d<210.*210.) {
        lo=textureLod(sea,vec3(q/512.+64.5/128.,4.),0.);
        if(d<=144.*144.)return lo;
    }
    if(d<960.*960.) {
        md=textureLod(sea,vec3(q/2048.+64.5/128.,5.),0.);
        if(d<=740.*740.)return mix(lo,md,smoothstep(144.*144.,210.*210.,d));
    }
    vec4 hi=textureLod(sea,vec3(q/8192.+64.5/128.,6.),0.);
    return mix(md,hi,smoothstep(740.*740.,960.*960.,d))*
           (1.-smoothstep(2600.*2600.,3900.*3900.,d));
}

// Interpolate the complex first-order response beta/(beta+i*omega).
// Rational cardinal functions on three geometrically spaced poles
// preserve the open-water response, including the phase lag.
float relaxedWind(vec3 history,vec3 d) {
    return dot(history,(1.+d)*d.yzx*d.zxy);
}

vec4 waveGain(vec2 cell,WaterSite site,bool slopes) {
    float wind=length(breeze.xy);
    if(wind==0.)return vec4(0.);
    vec4 response=windHistory(cell);
    float speed2=site.wind*site.wind;
    const vec4 rates=vec4(.01,.1,1.,10.);
    vec4 d=(speed2-rates)/(speed2+rates);
    vec3 terms=response.xyz*vec3(101.,-121.,101.)/81.;
    vec4 gust=vec4(vec2(.06457,1.11125)*(speed2*response.x),
                   relaxedWind(terms,d.yzw),relaxedWind(terms,d.xyz));
    // The flight model uses neutral sigma_u=2.39 u* at ten metres.
    vec4 speed=wind*max(vec4(0.),site.wind+.07282*gust);
    vec4 velocity=log2(max(vec4(.00001),speed/4.8));
    float reach=log2(max(.00001,site.reach*site.reach));
    vec4 shift=velocity+reach;
    vec4 gain=vec4(waveMoments(shift.x,velocity.x,slopes).x,
                   waveMoments(shift.y,velocity.y,slopes).y,
                   waveMoments(shift.z,velocity.z,slopes).z,
                   waveMoments(shift.w,velocity.w,slopes).w);
    gain*=min(vec4(1.),speed/.73868665);
    float height=.42945*exp2(.556667*shift.x+.33*velocity.x);
    float limit=min(1.,.55*depthAt(site)/max(height,.0001));
    if(slopes) {
        // Subcritical pressure-driven wrinkles respond much faster than
        // the growth of regular waves (Perrard et al. eq. 5.6).
        float friction=.0305*wind*max(0.,site.wind+.07282*response.w);
        gain.w=max(gain.w,.2636*friction*sqrt(friction));
    }
    return gain*limit;
}
