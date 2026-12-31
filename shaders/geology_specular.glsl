#ifndef EXPLORA_GEOLOGY_SPECULAR
#define EXPLORA_GEOLOGY_SPECULAR

// Isotropic GGX with correlated Smith visibility and footprint-filtered
// secondary mineral/quartz/ice facet lobe. Roughness adds in squared space
// (variance addition) so energy and apparent sheen stay stable across altitude.
float geologyNDF(float alpha,float nh) {
    float a=alpha*alpha;
    float t=1.+(a-1.)*nh*nh;
    return .318309886*a/(t*t);
}

float geologySurfaceShine(vec3 n,vec3 V,vec3 L,vec3 sparkle,float scale,
                          float F0,float alpha,float glintWeight,float glintAlpha) {
    vec3 h=L+V;
    h*=inversesqrt(max(dot(h,h),1.e-7));
    float nh=clamp(dot(n,h),0.,1.);
    float nv=max(0.,dot(n,V));
    float nl=max(0.,dot(n,L));
    float vh=clamp(dot(V,h),0.,1.);
    float u=1.-vh;
    float u2=u*u;
    float F=F0+(1.-F0)*u2*u2*u;
    float broad=smoothstep(.03,2.5,scale);
    float effAlpha=sqrt(alpha*alpha+.032*broad*broad);
    float a=effAlpha*effAlpha;
    float view=nl*sqrt(a+(1.-a)*nv*nv);
    float light=nv*sqrt(a+(1.-a)*nl*nl);
    float kernel=geologyNDF(effAlpha,nh);
#ifndef MIRRORED
    if(glintWeight>0. && scale<1.6) {
        float dotH=clamp(dot(sparkle,h),0.,1.);
        float gAlpha=sqrt(glintAlpha*glintAlpha+.09*scale*scale);
        float tiny=geologyNDF(gAlpha,dotH);
        float fade=1.-smoothstep(.08,1.6,scale);
        // Subtle snow/ice micro-facet crystal sparkle, variance-filtered by scale
        // so individual crystal glints vanish cleanly before Nyquist.
        if(glintAlpha<.07 && scale<.95) {
            float cFade=1.-smoothstep(.03,.95,scale);
            float cAlpha=sqrt(.034*.034+.085*scale*scale);
            float crystal=geologyNDF(cAlpha,dotH);
            tiny=mix(tiny,crystal,.18*cFade*cFade);
        }
        kernel=mix(kernel,tiny,glintWeight*fade*fade);
    }
#endif
    float response=F*kernel*.5*nl/max(.025,view+light);
    return response*smoothstep(.0,.19,nv);
}

float geologyShine(vec3 n,vec3 V,vec3 L,vec3 sparkle,float scale,float wet,float snow,float cover) {
    float wetIce=max(wet,snow);
    float F0=mix(.040,.020,wetIce);
    float alpha=mix(.52,.19,wet);
    alpha=mix(alpha,.46,snow*(1.-wet));
    F0=mix(F0,.024,cover*(1.-wetIce));
    alpha=mix(alpha,.78,cover*(1.-wetIce));
    float glint=mix(.08,.15,max(snow,wet*.6))*(1.-cover);
    float gAlpha=mix(.085,.058,max(snow,wet));
    float response=geologySurfaceShine(n,V,L,sparkle,scale,F0,alpha,glint,gAlpha);
    return response*mix(1.,.14,cover*(1.-snow));
}

#endif
