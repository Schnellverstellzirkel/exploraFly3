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
    const float span=.85; // water::patchSpan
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
    // L2 normalization preserves the variance of independent phases. Using p=4
    // weights v = b^2(b^2 + 2 b_x b_y b_z) keeps each hex core coherent across
    // longer swell crests while preserving exact C1 height & slope continuity
    // (at b_z=0, normal derivative dn v = -2 v drops out after normalization).
    vec3 b=vec3(1.-r.x-r.y,r);
    vec3 b2=b*b;
    vec3 v=b2*(b2+2.*b.x*b.y*b.z);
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

// Vectorized 4-corner Hermite value noise in [0, 1] for low-ALU macro wind
// patterns. Uses pure world coordinates for camera invariance.
float waveNoise(vec2 p) {
    vec2 fl=floor(p);
    vec2 f=p-fl;
    f=f*f*(3.-2.*f);
    uvec2 i=uvec2(ivec2(fl));
    uvec4 x=uvec4(i.x,i.x+1u,i.x,i.x+1u);
    uvec4 y=uvec4(i.y,i.y,i.y+1u,i.y+1u);
    uvec4 h=x*0x9e3779b9u+y*0x85ebca77u;
    h=(h^(h>>16u))*0x7feb352du;
    h=h^(h>>15u);
    vec4 v=vec4(h>>8u)*(1./16777216.);
    vec2 rows=mix(v.xz,v.yw,f.x);
    return mix(rows.x,rows.y,f.y);
}

// Macro marine boundary-layer gust corridors, cat's-paws and feathered
// Langmuir circulation windrow slicks in world-stable, wind-aligned space.
// Returns vec3(gMacro, gCat, slick). Zero texture lookups, camera-invariant.
vec3 macroWindField(vec2 cell,float wind,bool needSlick) {
    vec2 windDir=breeze.xy/wind;
    vec2 wpos=cell*grid.eye.w;
    float u=dot(wpos,windDir);
    float v=dot(wpos,vec2(-windDir.y,windDir.x));
    float t=options.x;
    float driftLarge=.55*wind*t;
    // Low-frequency eddy warp curves corridors & windrows organically.
    float w0=waveNoise(vec2((u-.35*driftLarge)*(1./540.),v*(1./360.))+vec2(17.3,41.7))-.5;
    // Broad MABL gust corridors (~580 m along-wind x 145 m cross-wind).
    float gMacro=waveNoise(vec2((u-driftLarge)*(1./580.),(v+140.*w0)*(1./145.))+vec2(3.1,9.7))-.5;
    // Faster cat's-paw gust plumes (~180 m x 56 m, +7 deg off mean wind).
    float uCat=u*.9925+v*.1219;
    float vCat=-u*.1219+v*.9925;
    float gCat=waveNoise(vec2((uCat-.85*wind*t)*(1./180.),(vCat+52.*w0)*(1./56.))+vec2(71.4,23.9))-.5;
    // Soft, feathered Langmuir convergence slicks (~240 m x 52 m), naturally
    // curved by eddy warp + gusts and broken up inside strong wind gusts
    // (turbulent mixing disrupts surfactant films; Alpers & Huhnerfuss 1989).
    float slick=.137;
    if(needSlick) {
        vec2 rel=relativeXY(grid,cell);
        float dist2=dot(rel,rel);
        if(dist2<4500.*4500.) {
            float uLang=(u-.16*wind*t)*(1./240.);
            float vLang=(v+46.*w0+22.*gCat)*(1./52.);
            float psi=waveNoise(vec2(uLang,vLang)+vec2(113.2,57.6))-.5;
            // Smooth bell-shaped profile (s^2) avoids sharp tracks in sun glint.
            float s=1.-smoothstep(0.,.22,abs(psi));
            float calm=smoothstep(-.22,.16,-gCat-.35*gMacro);
            float raw=s*s*calm;
            slick=mix(raw,.137,smoothstep(1800.*1800.,4500.*4500.,dist2));
        }
    }
    return vec3(gMacro,gCat,slick);
}

vec4 waveGain(vec2 cell,WaterSite site,bool slopes) {
    float wind=length(breeze.xy);
    if(wind==0.)return vec4(0.);
    vec4 response=windHistory(cell);
    vec3 macro=macroWindField(cell,wind,slopes);
    float gMacro=macro.x,gCat=macro.y;
    float speed2=site.wind*site.wind;
    const vec4 rates=vec4(.01,.1,1.,10.);
    vec4 d=(speed2-rates)/(speed2+rates);
    vec3 terms=response.xyz*vec3(101.,-121.,101.)/81.;
    vec4 gust=vec4(vec2(.06457,1.11125)*(speed2*response.x),
                   relaxedWind(terms,d.yzw),relaxedWind(terms,d.xyz));
    // Couple wind-aligned MABL gusts & cat's-paws into effective wind speed
    // across relaxation timescales (long swell immune, short waves responsive).
    // Near sheltered fjord wind-onset thresholds this carves glassy lees vs
    // crisp cat's-paw plumes automatically through WaveBalance's viscous cutoff.
    float gustSpeed=.24*gMacro+.22*gCat;
    vec4 macroSpeed=vec4(.05*gMacro,.18*gMacro+.08*gCat,gustSpeed,1.15*gustSpeed)*site.wind;
    // The flight model uses neutral sigma_u=2.39 u* at ten metres.
    vec4 speed=wind*max(vec4(0.),site.wind+.07282*gust+macroSpeed);
    vec4 velocity=log2(max(vec4(.00001),speed/4.8));
    float reach=log2(max(.00001,site.reach*site.reach));
    vec4 shift=velocity+reach;
    vec4 gain=vec4(waveMoments(shift.x,velocity.x,slopes).x,
                   waveMoments(shift.y,velocity.y,slopes).y,
                   waveMoments(shift.z,velocity.z,slopes).z,
                   waveMoments(shift.w,velocity.w,slopes).w);
    gain*=min(vec4(1.),speed/.73868665);
    float height=.558*exp2(.556667*shift.x+.33*velocity.x);
    float limit=min(1.,.55*depthAt(site)/max(height,.0001));
    // Transient gust-stress excitation & Marangoni surfactant slick damping
    // (Alpers & Huhnerfuss 1989): short gravity & capillary bands vary strongly
    // while long ocean swell stays continuous and coherent across slicks.
    float gustEnv=1.25*gMacro+.90*gCat;
    float slick=macro.z*smoothstep(.28,.62,site.wind);
    vec4 pattern=vec4(clamp(1.+.22*gMacro,.86,1.14),
                      clamp(.99+.48*gustEnv,.60,1.42)*(1.-.10*slick),
                      clamp(1.+.88*gustEnv,.38,1.62)*(1.-.36*slick),
                      clamp(1.01+1.08*gustEnv,.28,1.72)*(1.-.48*slick));
    if(slopes) {
        // Subcritical pressure-driven wrinkles respond much faster than
        // the growth of regular waves (Perrard et al. eq. 5.6).
        float friction=.0305*wind*max(0.,site.wind+.07282*response.w+1.15*gustSpeed*site.wind);
        float wrinkle=.2636*friction*sqrt(friction)*(1.-.48*slick);
        gain.w=max(gain.w*pattern.w,wrinkle);
        gain.xyz*=pattern.xyz;
    } else {
        gain*=pattern;
    }
    return gain*limit;
}
