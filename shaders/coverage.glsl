#ifndef FLY_COVERAGE
#define FLY_COVERAGE
// The integral over a complete cycle equals duty. A footprint can
// include fractional cycles at either end and any number between.
float stripeSum(float q, float duty){
    return floor(q)*duty+min(fract(q),duty);
}
float stripes(float phase,float duty,float footprint){
    float width=max(.0001,footprint);
    float left=fract(phase)+.5*(duty-width);
    return clamp((stripeSum(left+width,duty)-stripeSum(left,duty))/width,0.,1.);
}

float segment(float phase, float lo,float hi,float footprint){
    float width=max(.0001,footprint);
    return clamp((min(phase+.5*width,hi)-max(phase-.5*width,lo))/width,0.,1.);
}

// Integral of a pixel square projected on the line normal. Both ends
// of the trapezoid are quadratic in the edge offset. For a projection
// parallel to a pixel side the central ramp covers the entire width.
float lineArea(float x,vec2 span){
    float a=max(max(span.x,span.y),1.e-9);
    float b=max(min(span.x,span.y),1.e-10);
    float s=.5*(a+b)-abs(x);
    float tip=clamp(s,0.,b);
    float fraction=(max(0.,s-b)+tip*tip*(.5/b))/a;
    return x<0.?fraction:1.-fraction;
}
#endif
