#ifndef FLY_BOUGH_AXES
#define FLY_BOUGH_AXES
// x,y measured in crown radii. z in half-heights above mid-stem.
const vec2 boughSpan=vec2(1.25,1.34);
const vec2 boughScale=vec2(28./64.,36./80.)/boughSpan;
const vec2 boughGrid=vec2(1./16.,1./24.);
const float boughTau=6.28318530718;
const float boughDepthSpan=3.2;
mat3 boughAxes(uint id) {
    float a;
    vec2 cs;
    if(id<12u) {
        a=float(id)*(boughTau/12.);
        cs=vec2(1.,0.);
    }else if(id<20u){
        a=float(id-12u)*(boughTau/8.);
        cs=vec2(.866025404,.5);
    }else if(id<24u) {
        a=float(id-20u)*(boughTau/4.);
        cs=vec2(.866025404,-.5);
    }else if(id<30u) {
        a=float(id-24u)*(boughTau/6.);
        cs=vec2(.5,.866025404);
    }else{
        a=0.;
        cs=vec2(0.,id==30u?1.:-1.);
    }
    vec2 dir=vec2(cos(a),sin(a));
    return mat3(vec3(-dir.y,dir.x,0.),vec3(-dir*cs.y,cs.x),vec3(dir*cs.x,cs.y));
}
#endif
