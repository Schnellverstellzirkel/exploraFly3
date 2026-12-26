// Exact one-dimensional integral of the repeating painted interval across
// the projected box. Its average remains stable through the sampling limit.
float integral(float t,float duty){return floor(t)*duty+min(fract(t),duty);}
float lineRepeat(float t,float duty,float pixel){
    float w=max(.001,pixel),l=fract(t)+.5*(duty-w);
    return sat((integral(l+w,duty)-integral(l,duty))/w);
}
float rect(float p,float radius,float pixel){
    float w=max(.0005,pixel);
    return sat((min(p+.5*w,radius)-max(p-.5*w,-radius))/w);
}
