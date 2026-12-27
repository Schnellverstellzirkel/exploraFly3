#ifndef FLY_WEARABLE_GLSL
#define FLY_WEARABLE_GLSL

// The glare pyramid, lens and encoder all see the same resolved signal.
const vec3 weights=vec3(.2126,.7152,.0722);

vec3 expandColor(vec3 c) {
    float r=c.x-c.z;
    return vec3(r+c.y,c.x+c.z,r-c.y)/max(.001,1.-12.*max(0.,c.x));
}

// Circle of confusion in delivered pixels. A fixed hyperfocal lens has
// no far blur. The wider interactive mount follows the measured diopter.
// The support bounds must be identical at dilation and at the final gather.
float nearCoC(float depth,float wide,float scaleY,float focusD) {
    float d=abs(depth);
    if(d<.05)return 0.;
    float diopter=d>=64000.?0.:1./d;
    if(wide<.5)return min(1.40*max(0.,diopter-1./1.50),2.6)*scaleY;
    float diff=diopter-focusD;
    return min(1.42*max(0.,abs(diff)-.62),diff>=0.?5.3:2.4)*scaleY;
}

const float blackFloor=.00065;
float stops(float luminance) {
    return log2(max(blackFloor,luminance));
}
#endif
