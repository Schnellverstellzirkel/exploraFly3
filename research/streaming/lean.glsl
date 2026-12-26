// Alternate receiver layouts for the same packed shadow image.
const uint stepCode=(15u*(1u<<23u)+63u)/127u;
const uint epsBits=124u<<23u;
uvec4 horizonQuad(sampler2D atlas,vec2 cell,out vec2 f) {
    vec2 p=sweep.x>0.?cell.yx:cell;
    p.y-=sweep.z*((p.x-sweep.w)*sweep.y);
    if(sweep.x>0.)p=p.yx;
    f=fract(p);
    return floatBitsToUint(textureGather(atlas,(floor(p)+1.)*grid.anchor.zw,0));
}
vec4 weights(vec2 f) {
    return vec4((1.-f.x)*f.y,f.x*f.y,f.x*(1.-f.y),(1.-f.x)*(1.-f.y));
}
vec4 widths(uvec4 q) {
    return uintBitsToFloat(epsBits+((q>>15u)&127u)*stepCode);
}
float solarCoverage(float d,float r) {
    float x=clamp(d/r,-1.,1.);
    float x2=x*x;
    return .5+x*((5185./8192.)+x2*((-660./8192.)-x2*(429./8192.)));
}
float groundLight(sampler2D atlas,vec2 cell) {
    vec2 f;
    uvec4 q=horizonQuad(atlas,cell,f);
    uvec4 mag=(q>>4u)&0x07fc0000u;
#if FORMAT == 12
    // At |d| + .125 >= 2r and r >= .125, |d| >= r. A coherent
    // sign across all four corners then guarantees saturation.
    uvec4 bound=((q>>15u)&127u)*stepCode+(1u<<23u)+(2u<<18u);
    if(all(greaterThanEqual(mag,bound))){
        if(all(lessThan(q,uvec4(0x80000000u))))return 1.;
        if(all(greaterThanEqual(q,uvec4(0x80000000u))))return 0.;
    }
#endif
    vec4 d=uintBitsToFloat((epsBits-(2u<<18u))+mag)-.125;
    d=uintBitsToFloat(floatBitsToUint(d)|(q&0x80000000u));
    vec4 r=widths(q);
#if FORMAT >= 13
    // On an exposed leading vertex its terrain height is the caster
    // for the next interval. Normalized angular distance along that
    // linear segment is the same as at the trailing vertex.
    if(sweep.x>0.){d=d.zyxw;r=r.zyxw;f=f.yx;}
    vec2 distance=mix(d.wz,d.xy,f.y);
    vec2 radius=mix(r.wz,r.xy,f.y);
    vec2 first=sweep.y<0.?vec2(distance.y,radius.y):vec2(distance.x,radius.x);
#if FORMAT == 13
    if(first.x>0.)f.x=sweep.y<0.?0.:1.;
#else
    f.x=mix(f.x,sweep.y<0.?0.:1.,solarCoverage(first.x,first.y));
#endif
    return solarCoverage(mix(distance.x,distance.y,f.x),mix(radius.x,radius.y,f.x));
#else
    vec4 w=weights(f);
    return solarCoverage(dot(d,w),dot(r,w));
#endif
}

vec2 airEnvelopeAt(sampler2D atlas,vec2 cell) {
    vec2 f;
    uvec4 q=horizonQuad(atlas,cell,f);
    vec4 w=weights(f);
    vec4 c=vec4(q&32767u);
    vec4 mid=min(c*.125-128.,c*4.-2112.);
    mid=mix(mid,vec4(-4096.),equal(c,vec4(0.)));
    return vec2(dot(mid,w),dot(widths(q),w));
}

float airLight(sampler2D atlas,vec2 cell,float z) {
    vec2 upper=vec2(textureSize(atlas,0))-2.5;
    vec2 drop=vec2(0.);
    if(any(greaterThan(max(1.5-cell,cell-upper),vec2(0.)))){
        if(any(lessThan(upper,vec2(1.5))))return 1.;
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
        drop=clamp(tangent,1.e-5,114.58865)*(steps*grid.eye.w*length(dir));
        if(z+drop.y>3969.)return 1.;
        cell=clamp(boundary,vec2(1.5),upper);
    }
    vec2 e=airEnvelopeAt(atlas,cell);
    return solarCoverage(z-e.x+.5*(drop.x+drop.y),e.y+.5*(drop.x-drop.y));
}
