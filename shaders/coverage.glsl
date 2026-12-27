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
#endif
