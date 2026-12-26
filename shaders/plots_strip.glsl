// If the normal has absolute components a >= b, the projection of
// the unit pixel is the sum of two uniforms of widths a and b. Its
// density is trapezoidal. Evaluate the smaller tail for either sign.
float stripCDF(float x,vec2 widths) {
    float a=widths.x,b=widths.y;
    float s=abs(x);
    float t=max(0.,.5*(a+b)-s);
    float tail=t<b?t*t/(2.*a*max(b,.000001)):max(0.,.5-s/a);
    return x<0.?tail:1.-tail;
}

float stripCoverage(float d,float halfWidth,vec2 widths){
    return max(0.,stripCDF(halfWidth-d,widths)-stripCDF(-halfWidth-d,widths));
}
