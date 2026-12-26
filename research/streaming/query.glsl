// Return ground signed distance (positive in light), centre and penumbra
// radius in metres. Only the channels consumed by a caller need decoding.
vec3 envelopeAt(sampler2D atlas,vec2 cell,bool terrain) {
    vec2 p=sweep.x>0.?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    if (sweep.x>0.) p=p.yx;
#if FORMAT >= 2
    // Gather the nearest 2×2 neighbourhood. Centre the coordinate on its
    // crossing so sub-texel rounding never selects the neighbouring quad.
    vec2 f=fract(p);
    vec4 w=vec4((1.-f.x)*f.y,f.x*f.y,f.x*(1.-f.y),(1.-f.x)*(1.-f.y));
    uvec4 q=floatBitsToUint(textureGather(atlas,(floor(p)+1.)*grid.anchor.zw,0));
    uvec4 mag=((q>>22u)&511u)-2u;
    vec4 d=uintBitsToFloat((124u<<23u)+(mag<<18u))-.125;
    d=uintBitsToFloat(floatBitsToUint(d)|(q&0x80000000u));
    uvec4 code=(q>>15u)&127u;
#if FORMAT >= 4
    const uint stepCode=(15u*(1u<<23u)+63u)/127u;
    vec4 r=uintBitsToFloat(floatBitsToUint(.125)+code*stepCode);
#elif FORMAT == 3
    const uint stepCode=(11u*(1u<<23u)+63u)/127u;
    vec4 r=uintBitsToFloat(floatBitsToUint(1.6)+code*stepCode);
#else
    vec4 r=1.6*exp2(vec4(code)*(11./127.));
#endif
    vec4 c=vec4(q&32767u);
    vec4 mid=min(c*.125-128.,c*4.-2112.);
    mid=mix(mid,vec4(-4096.),equal(c,vec4(0.)));
    float radius=dot(r,w);
#if FORMAT >= 8
    vec3 original=vec3(dot(d,w),dot(mid,w),radius);
#if FORMAT == 8
    if(!terrain)return original;
#endif
    // Order the footprint by distance down the sun beam, then across it.
    // This lets the two rows share a single interpolation rule.
    if(sweep.x>0.){
        f=f.yx; d=d.wzxy; r=r.wzxy; mid=mid.wzxy;
    }else{
        d=d.wxzy; r=r.wxzy; mid=mid.wxzy;
    }
    if(sweep.y<0.){
        f.x=1.-f.x; d=d.zwxy; r=r.zwxy; mid=mid.zwxy;
    }
    f.x=max(.0001,f.x);
    vec2 h=mix(mid.xz,mid.yw,f.y);
    vec2 e=mix(d.xz,d.yw,f.y);
    vec2 a=mix(r.xz,r.yw,f.y);
#if FORMAT >= 9
    if(!terrain){
        // A successor's exclusive horizon includes every blocker before
        // the receiver. Backtrack that envelope over the remaining step.
        float c=length(sun.xy);
        const vec2 limbs=vec2(.00465003352,-.00465003352);
        vec2 tangent=(sun.zz+limbs*c)/max(vec2(1.e-8),c-limbs*sun.z);
        vec2 drop=clamp(tangent,1.e-5,114.58865)*
                  ((1.-f.x)*grid.eye.w*sqrt(1.+sweep.z*sweep.z));
        float r0=max(.000001,a.y-.5*(drop.x-drop.y));
        vec3 next=vec3(0.,h.y+.5*(drop.x+drop.y),r0);
#if FORMAT == 10
        return h.y< -64.?original:next;
#else
        return next;
#endif
    }
#endif
#if FORMAT == 8
    // Reconstruct inclusive envelopes on each row before interpolating
    // across the rays. The original upper and lower scans are exclusive.
    vec2 top=max(vec2(0),d.xy+r.xy);
    vec2 bottom=max(vec2(0),d.xy-r.xy);
    vec2 delta=.5*(top+bottom);
    vec2 reduce=.5*(top-bottom);
    e.x-=mix(delta.x,delta.y,f.y);
    a.x-=mix(reduce.x,reduce.y,f.y);
    h.x+=mix(delta.x,delta.y,f.y);
#elif FORMAT == 9
    // At the exact sub-texel azimuth of the receiver, let the prior
    // vertex compete with the two inherited angular horizons.
    vec2 delta=max(vec2(0),e.x+vec2(a.x,-a.x));
    e.x-=.5*(delta.x+delta.y);
    h.x+=.5*(delta.x+delta.y);
    a.x-=.5*(delta.x-delta.y);
#else
    if(e.x>0.){
        e.x=0.;
        a.x=0.;
    }
#endif
    return vec3(mix(e.x,e.y,f.x),mix(h.x,h.y,f.x),max(.000001,mix(a.x,a.y,f.x)));
#elif FORMAT == 6
    // Differentiate the bilinearly interpolated horizon, undo the shear,
    // then project onto the direction across the light ray. A tilted line
    // on the solar disc has a larger projected penumbra.
    float dx=mix(mid.z-mid.w,mid.y-mid.x,f.y);
    float dy=mix(mid.x-mid.w,mid.y-mid.z,f.x);
    vec2 g=sweep.x>0.?vec2(dy,dx):vec2(dx,dy);
    float s=sweep.z*sweep.y;
    float normalSlope=((1.+s*s)*g.y-s*g.x)*inversesqrt(1.+s*s)/grid.eye.w;
    radius*=sqrt(1.+dot(sun.xy,sun.xy)*normalSlope*normalSlope);
#endif
    return vec3(dot(d,w),dot(mid,w),radius);
#else
    vec4 v=textureLod(atlas,gridUv(grid,p),0.);
#if FORMAT == 1
    float r=1.6*exp2(v.b*11.);
    return vec3((v.a*8.-4.)*r,dot(v.rg,vec2(4080.,255./16.))-128.,r);
#else
    return vec3(1.-.5*(v.z+v.w),.5*(v.x+v.y),1.6+.5*(v.y-v.x));
#endif
#endif
}
vec3 envelopeAt(sampler2D atlas,vec2 cell) {
    return envelopeAt(atlas,cell,false);
}
#if FORMAT >= 4
// Odd constrained least-squares approximation of the visible area of a
// circular segment. The two endpoints are exact and the function monotone.
float solarCoverage(float d,float r) {
    float x=clamp(d/r,-1.,1.);
    float x2=x*x;
    return .5+x*((5185./8192.)+x2*((-660./8192.)-x2*(429./8192.)));
}
float groundLight(sampler2D atlas,vec2 cell) {
    vec3 e=envelopeAt(atlas,cell,true);
    return solarCoverage(e.x,e.z);
}
float airLight(sampler2D atlas,vec2 cell,float z) {
    // At most a 1.5-cell margin is needed to keep the sheared bilinear
    // footprint from wrapping across the far side of the island atlas.
    vec2 upper=vec2(textureSize(atlas,0))-2.5;
    if(all(greaterThanEqual(cell,vec2(1.5))) && all(lessThanEqual(cell,upper))){
        vec3 e=envelopeAt(atlas,cell);
        return solarCoverage(z-e.y,e.z);
    }
    // Trace backwards to the first point inside the padded atlas. The
    // submerged map perimeter adds no new blockers on the way out.
    vec2 dir=sweep.x>0.?sweep.zy:sweep.yz;
    vec2 delta=cell-clamp(cell,vec2(1.5),upper);
    if(any(lessThan(delta*dir,vec2(0.))))return 1.;
    vec2 t=abs(delta)/max(abs(dir),vec2(1.e-8));
    float steps=max(t.x,t.y);
    vec2 boundary=cell-steps*dir;
    if(any(lessThan(boundary,vec2(1.49)))||any(greaterThan(boundary,upper+.01)))return 1.;
    float h=length(sun.xy);
    const vec2 limbs=vec2(.00465003352,-.00465003352);
    vec2 tangent=(sun.zz+limbs*h)/max(vec2(1.e-8),h-limbs*sun.z);
    vec2 drop=clamp(tangent,1.e-5,114.58865)*(steps*grid.eye.w*length(dir));
    if(z+drop.y>3969.)return 1.;
    vec3 e=envelopeAt(atlas,clamp(boundary,vec2(1.5),upper));
    return solarCoverage(z-e.y+.5*(drop.x+drop.y),e.z+.5*(drop.x-drop.y));
}
#else
float groundLight(sampler2D atlas,vec2 cell) {
    vec3 e=envelopeAt(atlas,cell);
    return smoothstep(-e.z,e.z,e.x);
}
float airLight(sampler2D atlas,vec2 cell,float z) {
    vec2 uv=gridUv(grid,cell);
    if(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1))))return 1.;
    vec3 e=envelopeAt(atlas,cell);
    return smoothstep(e.y-e.z,e.y+e.z,z+.7);
}
#endif
