#ifndef FLY_WEARABLE_GLSL
#define FLY_WEARABLE_GLSL

// The glare pyramid, lens and encoder all see the same resolved signal.
const vec3 weights=vec3(.2126,.7152,.0722);

// A 1.6 mm f/2.2 lens over 3024 one-micron sites across a landscape crop.
// These are design values. The physical pupil and focus stay put when the
// viewfinder zooms. The other recording rig has its own measured response.
const float focal=.0016;
const float pupil=focal/2.2;
const float nativeWidth=.003024;
const float radius1080=.5*pupil*focal*1920./nativeWidth;

float opticalDisc(float depth,float focusD) {
    float z=abs(depth);
    if(z<.05)return 0.;
    float d=z>=64000.?0.:1./z;
    return radius1080*abs(d-focusD)/(1.-focal*focusD);
}

// Split a disc's variance between the four bilinear footprint taps and
// the expensive spatial gather. A uniform disc has variance r²/4 per
// axis. The wide lens only needs the second part within arm's reach.
float nearCoC(float depth,float wide,float scaleY,float focusD) {
    if(wide<.5) {
        float z=abs(depth);
        if(z<.05)return 0.;
        return min(1.40*max(0.,1./z-1./1.50),2.6)*scaleY;
    }
    float disc=opticalDisc(depth,focusD);
    return min(disc*smoothstep(1.05,1.55,disc),5.3)*scaleY;
}

// Keep in-focus body edges visible to the rolling shutter in the same
// max filter. A marker is inverse metres / 256, at most 1/64, below
// the .05 px disc gate. Analytic coverage carries its own timing.
float guideCoC(float depth,float wide,float scaleY,float focusD) {
    float marker=(depth<=-.05 && depth> -64960.) ? (1./256.)/max(.25,-depth) : 0.;
    return max(nearCoC(depth,wide,scaleY,focusD),marker);
}

const float blackFloor=.00065;
float stops(float luminance) {
    return log2(max(blackFloor,luminance));
}
#endif
