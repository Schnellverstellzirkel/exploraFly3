// Inputs are the untouched red-channel bits of one R32F textureGather.
// The four centres and half-widths remain in GLSL gather order, in metres.
// The thresholds for complete shadow and full light are centre ± radius.
void decodeShadowBounds(uvec4 q,out vec4 centre,out vec4 radius) {
    const uint stepCode=(15u*(1u<<23u)+63u)/127u;
    radius=uintBitsToFloat(floatBitsToUint(.125)+((q>>15u)&127u)*stepCode);
    vec4 c=vec4(q&32767u);
    centre=min(c*.125-128.,c*4.-2112.);
    centre=mix(centre,vec4(-4096.),equal(c,vec4(0.)));
}

// Replace empty-ray sentinels (-4096 m) with the sea-level shadow floor of the
// neighbouring caster so cliff corners never pinch onto sheared grid lines.
void guardShadowSentinels(inout vec4 mid,inout vec4 r,float zRef) {
    if(min(min(mid.x,mid.y),min(mid.z,mid.w))>=-2000.)return;
    bvec4 empty=lessThan(mid,vec4(-2000.));
    if(all(empty))return;
    float rValid=max(max(empty.x?.125:r.x,empty.y?.125:r.y),
                     max(empty.z?.125:r.z,empty.w?.125:r.w));
    float cosElev=length(sun.xy);
    float drop=rValid*(max(0.,sun.z)*cosElev*(1./.00465003352));
    float floorH=min(zRef-4.*rValid,-drop);
    mid=mix(mid,vec4(floorH),empty);
    r=mix(r,vec4(rValid),empty);
}

// Monotone cubic Hermite (Fritsch-Carlson PCHIP) across four sheared rows.
// Eliminates C0 grid facets along curved ridges while remaining strictly
// monotone (zero ringing or overshoot) across sheer vertical cliff walls.
float shadowPchipSlope(float d0,float d1) {
    return d0*d1>0.?(2.*d0*d1)/(d0+d1):0.;
}

float shadowEvalPchip(vec4 y,float t,out float deriv,out vec2 segBounds) {
    float tc=clamp(t,0.,3.);
    float d0=y.y-y.x,d1=y.z-y.y,d2=y.w-y.z;
    float m1=shadowPchipSlope(d0,d1);
    float m2=shadowPchipSlope(d1,d2);
    float ya,yb,ma,mb,u;
    if(tc<1.){
        u=tc;ya=y.x;yb=y.y;ma=d0;mb=m1;
    }else if(tc<2.){
        u=tc-1.;ya=y.y;yb=y.z;ma=m1;mb=m2;
    }else{
        u=tc-2.;ya=y.z;yb=y.w;ma=m2;mb=d2;
    }
    segBounds=vec2(min(ya,yb),max(ya,yb));
    float u2=u*u,u3=u2*u;
    deriv=(t<0.||t>3.)?0.:(6.*u2-6.*u)*(ya-yb)+(3.*u2-4.*u+1.)*ma+(3.*u2-2.*u)*mb;
    return (2.*u3-3.*u2+1.)*ya+(u3-2.*u2+u)*ma+(-2.*u3+3.*u2)*yb+(u3-u2)*mb;
}

// Return signed distance on the ground, centre and penumbra radius.
// A gather at the meeting of four texels avoids sub-texel rounding across
// a boundary. Nonlinear codes are decoded before interpolation.
vec3 envelopeAt(sampler2D atlas,vec2 cell,out vec2 slope) {
    vec2 p=sweep.x>0.?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    if(sweep.x>0.)p=p.yx;
    vec2 f=fract(p);
    vec4 w=vec4((1.-f.x)*f.y,f.x*f.y,f.x*(1.-f.y),(1.-f.x)*(1.-f.y));
    uvec4 q=floatBitsToUint(textureGather(atlas,(floor(p)+1.)*grid.anchor.zw,0));

    uvec4 mag=((q>>22u)&511u)-2u;
    vec4 d=uintBitsToFloat((124u<<23u)+(mag<<18u))-.125;
    d=uintBitsToFloat(floatBitsToUint(d)|(q&0x80000000u));
    vec4 mid,r;
    decodeShadowBounds(q,mid,r);
    // Keep empty-ray sentinels from pulling neighbouring cliff edges onto grid lines.
    if(min(min(mid.x,mid.y),min(mid.z,mid.w))<-2000.){
        vec4 midClean=mid,rClean=r;
        guardShadowSentinels(midClean,rClean,0.);
        // Shift d consistently with the repaired mid on empty-ray corners.
        d+=mid-midClean;
        mid=midClean;
        r=rClean;
    }
    // First derivative of the same bilinear signed distance. Its
    // normal component can change across a sweep cell. Taper only
    // that component through the crossing before undoing the shear.
    slope=vec2(mix(d.z-d.w,d.y-d.x,f.y),mix(d.x-d.w,d.y-d.z,f.x));
    slope*=smoothstep(vec2(0.),vec2(.064),min(f,1.-f));
    if(sweep.x>0.)slope.y-=sweep.z*sweep.y*slope.x;
    else slope.x-=sweep.z*sweep.y*slope.y;
    return vec3(dot(d,w),dot(mid,w),dot(r,w));
}

vec3 envelopeAt(sampler2D atlas,vec2 cell) {
    vec2 unused;
    return envelopeAt(atlas,cell,unused);
}

// Constrained least-squares approximation of circular segment area.
// Exact endpoints, monotone, maximum error below .00166 of the disc.
float solarCoverage(float d,float r) {
    float x=clamp(d/r,-1.,1.);
    float x2=x*x;
    return .5+x*((5185./8192.)+x2*((-660./8192.)-x2*(429./8192.)));
}

// 3-point Gauss-Chebyshev 2nd-kind 2D circular solar disc integral over a
// single-gather pair of adjacent sheared rows (zero extra texture fetches).
float solarDiscPair(float z,vec2 mRow,vec2 rRow,float fRow,float majVar) {
    float rMax=max(rRow.x,rRow.y);
    float margin=sqrt(rMax*rMax+majVar)+.25;
    if(max(mRow.x,mRow.y)<z-margin)return 1.;
    if(min(mRow.x,mRow.y)>z+margin)return 0.;
    float invDPerp=sqrt(1.+sweep.z*sweep.z)/grid.eye.w;
    float halfRows=rMax*length(sun.xy)*invDPerp;
    float segMin=min(mRow.x,mRow.y),segMax=max(mRow.x,mRow.y);
    float slopeRow=mRow.y-mRow.x;
    float du=min(halfRows,.65)*.45;
    const float U[3]=float[3](.70710678,0.,-.70710678);
    const float S[3]=float[3](.70710678,1.,.70710678);
    const float W[3]=float[3](.25,.5,.25);
    float acc=0.;
    for(int k=0;k<3;++k){
        float t=fRow+U[k]*halfRows;
        float tc=clamp(t,0.,1.);
        float hU=mix(mRow.x,mRow.y,tc);
        float rU=mix(rRow.x,rRow.y,tc);
        float span=(t<0.||t>1.)?0.:abs(slopeRow)*du;
        float lo=max(segMin,hU-span),hi=min(segMax,hU+span);
        float hMid=.5*(lo+hi),hSub=.5*(hi-lo);
        float hc=sqrt(max(.015625,(rU*S[k])*(rU*S[k])+majVar+(1./3.)*hSub*hSub));
        acc+=W[k]*clamp(.5+.5*(z-hMid)/hc,0.,1.);
    }
    return acc;
}

float groundLight(sampler2D atlas,vec2 cell) {
    vec3 e=envelopeAt(atlas,cell);
    return solarCoverage(e.x,e.z);
}

// Project signed distance onto the pixel through its tangent
// plane. A solar disc of radius r has variance r²/4 along an axis,
// and a unit box has variance 1/12. Bound the differential for
// grazing pixels wider than one bilinear cell, and integrate across
// the 2D circular solar disc so steep cliff shadows on terrain/snow
// match water shadows seamlessly with zero hard lateral staircases.
float receiverLight(sampler2D atlas,vec2 cell,vec3 macro,vec3 V,float pixel) {
    bool swapped=sweep.x>0.;
    vec2 p=swapped?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    if(swapped)p=p.yx;
    vec2 f=fract(p);
    uvec4 q=floatBitsToUint(textureGather(atlas,(floor(p)+1.)*grid.anchor.zw,0));

    uvec4 mag=((q>>22u)&511u)-2u;
    vec4 d=uintBitsToFloat((124u<<23u)+(mag<<18u))-.125;
    d=uintBitsToFloat(floatBitsToUint(d)|(q&0x80000000u));
    vec4 mid,r;
    decodeShadowBounds(q,mid,r);
    if(min(min(mid.x,mid.y),min(mid.z,mid.w))<-2000.){
        vec4 midClean=mid,rClean=r;
        guardShadowSentinels(midClean,rClean,0.);
        d+=mid-midClean;
        r=rClean;
    }
    vec2 slope=vec2(mix(d.z-d.w,d.y-d.x,f.y),mix(d.x-d.w,d.y-d.z,f.x));
    slope*=smoothstep(vec2(0.),vec2(.064),min(f,1.-f));
    if(swapped)slope.y-=sweep.z*sweep.y*slope.x;
    else slope.x-=sweep.z*sweep.y*slope.y;
    float cosine=max(.12,dot(macro,V));
    vec3 pv=vec3(slope,0.)-macro*(dot(slope,V.xy)/cosine);
    float scale=pixel/grid.eye.w;
    float width2=dot(pv,pv)*scale*scale;
    float g2=dot(slope,slope);
    float support=width2*g2/(g2+.5*width2+1.e-8);
    float fMaj=swapped?f.y:f.x;
    float fRow=swapped?f.x:f.y;
    vec2 dRow=swapped?mix(d.wz,d.xy,fMaj):mix(d.wx,d.zy,fMaj);
    vec2 rRow=swapped?mix(r.wz,r.xy,fMaj):mix(r.wx,r.zy,fMaj);
    return solarDiscPair(0.,-dRow,rRow,fRow,support/3.);
}

float offshoreAirLight(sampler2D atlas,vec2 cell,float z,vec2 upper,float extraSpread2) {
    if(any(lessThan(upper,vec2(1.5))))return 1.;
    // Backtrack to the atlas. Over open water the two solar-limb heights
    // fall linearly, so the existing boundary sample suffices offshore.
    vec2 dir=sweep.x>0.?sweep.zy:sweep.yz;
    vec2 delta=cell-clamp(cell,vec2(1.5),upper);
    if(any(lessThan(delta*dir,vec2(0.))))return 1.;
    vec2 t=abs(delta)/max(abs(dir),vec2(1.e-8));
    float steps=max(t.x,t.y);
    vec2 boundary=cell-steps*dir;
    if(any(lessThan(boundary,vec2(1.49)))||any(greaterThan(boundary,upper+.01)))return 1.;
    float h=length(sun.xy);
    const vec2 limbs=vec2(.00465003352,-.00465003352); // ±tan(.00465)
    vec2 tangent=(sun.zz+limbs*h)/max(vec2(1.e-8),h-limbs*sun.z);
    vec2 drop=clamp(tangent,1.e-5,114.58865)*(steps*grid.eye.w*length(dir));
    if(z+drop.y>3969.)return 1.;
    vec3 e=envelopeAt(atlas,clamp(boundary,vec2(1.5),upper));
    float rad=e.z+.5*(drop.x-drop.y);
    return solarCoverage(z-e.y+.5*(drop.x+drop.y),sqrt(rad*rad+extraSpread2));
}

float airLight(sampler2D atlas,vec2 cell,float z) {
    // The margin keeps both axes of a sheared 2x2 footprint inside the
    // atlas. These outer cells are part of the islands' submerged shelf.
    vec2 upper=vec2(textureSize(atlas,0))-2.5;
    if(all(greaterThanEqual(cell,vec2(1.5))) && all(lessThanEqual(cell,upper))){
        bool swapped=sweep.x>0.;
        vec2 p=swapped?cell.yx:cell;
        p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
        if(swapped)p=p.yx;
        vec2 f=fract(p);
        uvec4 q=floatBitsToUint(textureGather(atlas,(floor(p)+1.)*grid.anchor.zw,0));
        vec4 mid,r;
        decodeShadowBounds(q,mid,r);
        guardShadowSentinels(mid,r,z);
        vec2 mRow=swapped?mix(mid.wz,mid.xy,f.y):mix(mid.wx,mid.zy,f.x);
        vec2 rRow=swapped?mix(r.wz,r.xy,f.y):mix(r.wx,r.zy,f.x);
        return solarDiscPair(z,mRow,rRow,swapped?f.x:f.y,0.);
    }
    return offshoreAirLight(atlas,cell,z,upper,0.);
}

// High-precision water shadow evaluation: 2x4 sheared horizon profile (2 L1-cached
// gathers), monotone cubic Hermite (PCHIP) silhouette reconstruction, 5-point
// Gauss-Chebyshev 2D circular solar disc integration, and exact anisotropic
// horizontal pixel-footprint anti-aliasing.
float waterLight(sampler2D atlas,vec2 cell,float z,vec3 ray,float pixel) {
    vec2 dims=vec2(textureSize(atlas,0));
    vec2 upper=dims-3.5;
    if(any(lessThan(cell,vec2(2.5))) || any(greaterThan(cell,upper))){
        return airLight(atlas,cell,z);
    }
    bool swapped=sweep.x>0.;
    vec2 p=swapped?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    if(swapped)p=p.yx;
    vec2 base=floor(p);
    vec2 f=fract(p);
    vec2 invSize=grid.anchor.zw;

    // Fetch 4 consecutive sheared rows [iRow-1, iRow, iRow+1, iRow+2] across [iMaj, iMaj+1].
    vec2 shiftRow=swapped?vec2(1.,0.):vec2(0.,1.);
    uvec4 q0=floatBitsToUint(textureGather(atlas,(base-shiftRow+1.)*invSize,0));
    uvec4 q1=floatBitsToUint(textureGather(atlas,(base+shiftRow+1.)*invSize,0));
    vec4 m0,r0,m1,r1;
    decodeShadowBounds(q0,m0,r0);
    decodeShadowBounds(q1,m1,r1);

    float fMaj=swapped?f.y:f.x;
    float fRow=swapped?f.x:f.y;
    vec2 m01=swapped?mix(m0.wz,m0.xy,fMaj):mix(m0.wx,m0.zy,fMaj);
    vec2 m23=swapped?mix(m1.wz,m1.xy,fMaj):mix(m1.wx,m1.zy,fMaj);
    vec2 r01=swapped?mix(r0.wz,r0.xy,fMaj):mix(r0.wx,r0.zy,fMaj);
    vec2 r23=swapped?mix(r1.wz,r1.xy,fMaj):mix(r1.wx,r1.zy,fMaj);
    vec4 ms=vec4(m01,m23);
    vec4 rs=vec4(r01,r23);

    // Anisotropic projective screen-pixel footprint on the horizontal water plane.
    float invStep=1./grid.eye.w;
    float shear=sweep.z*sweep.y;
    vec2 gRow=(swapped?vec2(1.,-shear):vec2(-shear,1.))*invStep;
    vec2 gMaj=(swapped?vec2(0.,1.):vec2(1.,0.))*invStep;
    float cosine=max(.12,-ray.z);
    vec2 vxy=-ray.xy;
    float dRowV=dot(gRow,vxy)/cosine;
    float dMajV=dot(gMaj,vxy)/cosine;
    float pxRow=min(3.,pixel*sqrt(dot(gRow,gRow)+dRowV*dRowV));
    float pxMaj=min(3.,pixel*sqrt(dot(gMaj,gMaj)+dMajV*dMajV));

    // Along-ray height slope across central rows (guarded against sentinels).
    float dmA=swapped?abs(m0.y-m0.z):abs(m0.y-m0.x);
    float dmB=swapped?abs(m1.x-m1.w):abs(m1.z-m1.w);
    bool validA=swapped?(min(m0.y,m0.z)>-2000.):(min(m0.y,m0.x)>-2000.);
    bool validB=swapped?(min(m1.x,m1.w)>-2000.):(min(m1.z,m1.w)>-2000.);
    float dmMaj=max(validA?dmA:0.,validB?dmB:0.);
    float majVar=(1./3.)*(dmMaj*pxMaj)*(dmMaj*pxMaj);

    // Exact fast-path early-out: PCHIP is strictly monotone within [mMin, mMax].
    float mMax=max(max(ms.x,ms.y),max(ms.z,ms.w));
    float mMin=min(min(ms.x,ms.y),min(ms.z,ms.w));
    float rMax=max(max(rs.x,rs.y),max(rs.z,rs.w));
    float margin=sqrt(rMax*rMax+majVar)+.25;
    if(mMax<z-margin)return 1.;
    if(mMin>z+margin)return 0.;

    guardShadowSentinels(ms,rs,z);
    rMax=max(max(rs.x,rs.y),max(rs.z,rs.w));

    float cosElev=length(sun.xy);
    float invDPerp=sqrt(1.+sweep.z*sweep.z)*invStep;
    float halfRows=rMax*cosElev*invDPerp;
    float wRow=sqrt(halfRows*halfRows+(1./3.)*pxRow*pxRow);
    float sampleHalf=min(wRow,1.45);
    float excessRow=max(0.,wRow-1.45);
    float du=sampleHalf*.28;
    float quadSpread=sqrt(du*du+excessRow*excessRow);

    const float U[5]=float[5](.8660254,.5,0.,-.5,-.8660254);
    const float S[5]=float[5](.5,.8660254,1.,.8660254,.5);
    const float W[5]=float[5](1./12.,3./12.,4./12.,3./12.,1./12.);
    float acc=0.;
    for(int k=0;k<5;++k){
        float t=(1.+fRow)+U[k]*sampleHalf;
        float deriv;
        vec2 segBounds;
        float hU=shadowEvalPchip(ms,t,deriv,segBounds);
        float tc=clamp(t,0.,3.);
        float rU=tc<1.?mix(rs.x,rs.y,tc)
                :(tc<2.?mix(rs.y,rs.z,tc-1.):mix(rs.z,rs.w,tc-2.));
        float span=abs(deriv)*quadSpread;
        float lo=max(segBounds.x,hU-span),hi=min(segBounds.y,hU+span);
        float hMid=.5*(lo+hi),hSub=.5*(hi-lo);
        float halfChord=sqrt(max(.015625,(rU*S[k])*(rU*S[k])+majVar+(1./3.)*hSub*hSub));
        acc+=W[k]*clamp(.5+.5*(z-hMid)/halfChord,0.,1.);
    }
    return acc;
}
