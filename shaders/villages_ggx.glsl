// Box transfer of a sinusoidal ridge, through the first zero of sinc.
// Max absolute error 0.00131 over [0,1]. Suppress the aliasing sidelobes.
float ridgeTransfer(float cycles){
    float q=min(1.,cycles*cycles);
    return (1.-q)*(1.+q*(-.644934+.144934*q));
}

// Height-correlated Smith / GGX with normal slope variation along T.
// Each input triple contains the dot products with view, light and half.
float ridgeReflection(vec3 n,vec3 t,float a2,float residual2,float factor){
    // Split a sinusoid at zero crossing. The positive and negative halves
    // have means ±2/pi and identical residual variance .5 - 4/pi^2.
    float mu=.636619772*sqrt(residual2);
    float scale=inversesqrt(1.+mu*mu);
    float delta=factor*.094715265*residual2;
    float ratio=a2/(a2+delta);
    float density=a2*sqrt(ratio)*.318309886;
    float weights=0.,response=0.;
    for(int i=0;i<2;++i){
        float m=i==0?-mu:mu;
        vec3 localN=max((n+t*m)*scale,vec3(0.));
        vec3 localT=(t-n*m)*scale;
        float g=1.+(a2-1.)*localN.z*localN.z+(ratio-1.)*localT.z*localT.z;
        vec2 len=sqrt(a2+(1.-a2)*localN.xy*localN.xy+delta*localT.xy*localT.xy);
        float vis=.5/max(.0001,dot(localN.yx,len));
        weights+=localN.x;
        response+=localN.x*localN.y*vis/(g*g);
    }
    return density*response/max(weights,.0001);
}
