// Fixed 128-point inverse transform. One workgroup handles a whole row.
// The two complex pairs carry four real fields through both dimensions.
layout(local_size_x=64) in;
const int N=128, area=N*N;
const float tau=6.28318530718;
const vec4 spans=vec4(216.,36.,6.,1.);
shared vec4 state[N];

vec2 times(vec2 a,vec2 b) { return vec2(a.x*b.x-a.y*b.y, a.x*b.y+a.y*b.x); }
vec2 imagTimes(vec2 a) { return vec2(-a.y,a.x); }

void butterfly(int lane,vec4 lo,vec4 hi,out vec4 even,out vec4 odd) {
    // The input pair differs in the high bit, so the bit reversed addresses
    // are consecutive. Size-2 butterfly does not need shared memory.
    int first=int(bitfieldReverse(uint(lane))>>25);
    state[first]=lo+hi;
    state[first+1]=lo-hi;
    for(int s=2;s<=64;s*=2){
        barrier();
        int t=lane&(s-1);
        int start=lane*2-t;
        float angle=tau*float(t)/float(2*s);
        vec2 w=vec2(cos(angle),sin(angle));
        vec4 a=state[start], b=state[start+s];
        vec4 r=vec4(times(b.xy,w),times(b.zw,w));
        // Each pair is disjoint within this stage.
        state[start]=a+r;
        state[start+s]=a-r;
    }
    even=state[lane];
    odd=state[lane+64];
}
