#ifndef FLY_BINDER_GLSL
#define FLY_BINDER_GLSL

// Both aggregate binder and paint have dielectric interfaces.
float fifthPower(float x){
    float y=x*x;
    return y*y*x;
}

// Dielectric Fresnel and height-correlated Smith visibility.
float smithGGX(float L,float V,float sum2,float D,float light,float view){
    float F=.04+.96*fifthPower(1.-.5*sqrt(sum2));
    return .5*D*F/max(1.e-5,L*view+V*light);
}

float binderGGX(float L,float V,float sum2,float alpha2){
    float h2=clamp((L+V)*(L+V)/max(1.e-8,sum2),0.,1.);
    float d=1.-(1.-alpha2)*h2;
    float D=alpha2/(3.14159265*d*d);
    float v=sqrt(alpha2+(1.-alpha2)*V*V);
    float l=sqrt(alpha2+(1.-alpha2)*L*L);
    return smithGGX(L,V,sum2,D,l,v);
}

#endif
