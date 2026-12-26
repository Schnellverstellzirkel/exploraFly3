// Buff and olive webbing use woven fibres. Fade each thread family at
// its own projected sampling limit. Ties wrapped around different axes
// retain continuous body-space phases.
vec3 webbing(int code,vec3 tint,vec3 p,vec3 footprint,vec3 normalBody) {
    vec3 rate=vec3(835.,746.,787.);
    vec3 thread=cos((2.*pi)*rate*p)*(1.-smoothstep(vec3(.26),vec3(.52),rate*footprint));
    vec3 weave=thread.yzx*thread.zxy;
    return tint*(1.+(code==13?.129:.112)*dot(normalBody*normalBody,weave));
}

// Sine-squared Charlie distribution with Neubelt visibility. For the
// chosen exponent the normalized D is 2(1-NoH²)/pi.
float fibreLobe(vec3 n,vec3 v,float nv,float nl) {
    vec3 h=v+sun.xyz;
    float nh=max(0.,dot(n,h));
    float sin2=1.-clamp(nh*nh/max(dot(h,h),1.e-10),0.,1.);
    return (.5/pi)*sin2/max(nv+nl-nv*nl,.0001);
}

// Hemispherical directional reflectance of exactly the lobe above for
// uniform incident radiance. See research/cockpit/cloth.py for the
// analytic integral and the bounded-domain rational approximation.
float fibreIntegral(float nv) {
    float x=sqrt(nv);
    float num=.75+x*(3.680772+x*(-3.570997-.177398*x));
    float den=1.+x*(5.009284+2.179239*x);
    return num/den;
}
