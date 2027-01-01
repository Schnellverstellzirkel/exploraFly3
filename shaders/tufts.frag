#version 460
layout(location=0) in vec4 shade;
layout(location=0) out vec4 result;
#ifdef TUFT_DUAL
layout(location=0,index=1) out vec4 coverage;
#endif

void main(){
#ifdef TUFT_SINGLE
    // RGB blending leaves the support's axial distance in HDR alpha.
    result=shade;
#else
    result=vec4(shade.rgb,1./gl_FragCoord.w);
#ifdef TUFT_DUAL
    coverage=vec4(shade.a);
#endif
#endif
}
