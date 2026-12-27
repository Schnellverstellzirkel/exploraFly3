#ifndef FLY_FIBRE_GLSL
#define FLY_FIBRE_GLSL
// Sine-squared Charlie distribution with Neubelt visibility. For the
// chosen exponent the normalized D is 2(1-NoH²)/pi.
float fibreLobe(vec3 n,vec3 v,vec3 l,float nv,float nl) {
    vec3 h=v+l;
    float nh=max(0.,dot(n,h));
    float sin2=1.-clamp(nh*nh/max(dot(h,h),1.e-10),0.,1.);
    return (.5/3.14159265)*sin2/max(nv+nl-nv*nl,.0001);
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
#endif
