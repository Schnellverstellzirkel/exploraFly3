#ifndef FLY_AZIMUTH_GLSL
#define FLY_AZIMUTH_GLSL

// pi * BRDF. Broaden a quadratic microflake material by a circular
// distribution of azimuth changes. Its first moment q is in [0,1).
// At every pair of elevations this preserves the azimuth integral.
// V and L are positive cosines. Pass |eye + light|^2 instead of
// 2 + 2 dot(eye,light) to retain precision near the forward peak.
float azimuthDiffuse(float L,float V,float sum2,float q){
    float a=L+V,d=1.+L*V;
    float c=1.-q*q,b=1.-q;
    return (c*d+(1.+q*q)*a)/(b*b*d+c*a+q*sum2);
}

#endif
