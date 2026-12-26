#ifndef EXPLORA_GEOLOGY_SPECULAR
#define EXPLORA_GEOLOGY_SPECULAR

// Isotropic GGX. A shared correlated Smith visibility term accounts for
// masking on the host facet. The small lobe scatters around the local
// mineral or ice orientation and merges smoothly as its footprint grows.
float geologyNDF(float alpha,float nh) {
    float a=alpha*alpha;
    float t=1.+(a-1.)*nh*nh;
    return .318309886*a/(t*t);
}

float geologyShine(vec3 n,vec3 V,vec3 L,vec3 sparkle,float scale,float wet,float snow,float cover) {
    vec3 h=L+V;
    h*=inversesqrt(max(dot(h,h),1.e-7));
    float nh=clamp(dot(n,h),0.,1.);
    float nv=max(0.,dot(n,V));
    float nl=max(0.,dot(n,L));
    float vh=clamp(dot(V,h),0.,1.);
    float F0=mix(.035,.020,max(wet,snow));
    float u=1.-vh;
    float F=F0+(1.-F0)*u*u*u*u*u;
    float broad=smoothstep(.03,2.,scale);
    float alpha=mix(.49,.24,wet)+.17*broad;
    float a=alpha*alpha;
    float view=nl*sqrt(a+(1.-a)*nv*nv);
    float light=nv*sqrt(a+(1.-a)*nl*nl);
    float kernel=geologyNDF(alpha,nh);
#ifndef MIRRORED
    if(scale<.64) {
        float dotH=clamp(dot(sparkle,h),0.,1.);
        float tiny=geologyNDF(.052+.24*scale,dotH);
        kernel=mix(kernel,tiny,(.09+.07*snow)*(1.-smoothstep(.03,.64,scale)));
    }
#endif
    float response=F*kernel*.5*nl/max(.025,view+light);
    return response*mix(1.,.20,cover)*smoothstep(.0,.19,nv);
}

#endif
