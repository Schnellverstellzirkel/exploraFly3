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

float groundLight(sampler2D atlas,vec2 cell) {
    vec3 e=envelopeAt(atlas,cell);
    return solarCoverage(e.x,e.z);
}

// Project signed distance onto the pixel through its tangent
// plane. A solar disc of radius r has variance r²/4 along an axis,
// and a unit box has variance 1/12. Bound the differential for
// grazing pixels wider than one bilinear cell.
float receiverLight(sampler2D atlas,vec2 cell,vec3 macro,vec3 V,float pixel) {
    vec2 slope;
    vec3 e=envelopeAt(atlas,cell,slope);
    float cosine=max(.12,dot(macro,V));
    vec3 q=vec3(slope,0.)-macro*(dot(slope,V.xy)/cosine);
    float scale=pixel/grid.eye.w;
    float width2=dot(q,q)*scale*scale;
    float g2=dot(slope,slope);
    float support=width2*g2/(g2+.5*width2+1.e-8);
    return solarCoverage(e.x,sqrt(e.z*e.z+support/3.));
}

float airLight(sampler2D atlas,vec2 cell,float z) {
    // The margin keeps both axes of a sheared 2x2 footprint inside the
    // atlas. These outer cells are part of the islands' submerged shelf.
    vec2 upper=vec2(textureSize(atlas,0))-2.5;
    if(all(greaterThanEqual(cell,vec2(1.5))) && all(lessThanEqual(cell,upper))){
        vec3 e=envelopeAt(atlas,cell);
        return solarCoverage(z-e.y,e.z);
    }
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
    return solarCoverage(z-e.y+.5*(drop.x+drop.y),e.z+.5*(drop.x-drop.y));
}
