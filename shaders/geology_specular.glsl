#ifndef EXPLORA_GEOLOGY_SPECULAR
#define EXPLORA_GEOLOGY_SPECULAR

// Isotropic GGX with correlated Smith visibility and footprint-filtered
// secondary mineral/quartz/ice facet lobe. Roughness adds in squared space
// (variance addition) so energy and apparent sheen stay stable across altitude.
float geologyNDF(float a,float nh) {
    float t=1.+(a-1.)*nh*nh;
    return .318309886*a/(t*t);
}

float geologySurfaceShine(vec3 n,vec3 V,vec3 L,vec3 sparkle,float scale,
                          float F0,float alpha,float glintWeight,float glintAlpha) {
    float nv=dot(n,V), nl=dot(n,L);
    if(min(nv,nl)<=0.)return 0.;
    vec3 h=L+V;
    h*=inversesqrt(max(dot(h,h),1.e-7));
    float nh=clamp(dot(n,h),0.,1.);
    float vh=clamp(dot(V,h),0.,1.);
    float u=1.-vh;
    float u2=u*u;
    float F=F0+(1.-F0)*u2*u2*u;
    float broad=smoothstep(.03,2.5,scale);
    float a=alpha*alpha+.032*broad*broad;
    float view=nl*sqrt(a+(1.-a)*nv*nv);
    float light=nv*sqrt(a+(1.-a)*nl*nl);
    float kernel=geologyNDF(a,nh);
#ifndef MIRRORED
    if(glintWeight>0. && scale<1.6) {
        float dotH=clamp(dot(sparkle,h),0.,1.);
        // Integrate unresolved crystal and mineral facets by adding
        // variance. The same lobe also covers wet rocks, with no switch
        // between two surface types at an arbitrary roughness threshold.
        float variance=glintAlpha*glintAlpha+.09*scale*scale;
        float tiny=geologyNDF(variance,dotH);
        float fade=1.-smoothstep(.08,1.6,scale);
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
