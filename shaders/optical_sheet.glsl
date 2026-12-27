// Average unpolarised light AFTER the multiple internal reflections
// of the clear optical sheet. Evaluate both faces at once, from either
// side. Surface roughness is independent of the thickness of the sheet.
vec2 sheet(float cosine,float index,float extinction){
    float eta2=index*index;
    float ct=sqrt(eta2-1.+cosine*cosine);
    vec2 k=vec2(1.,eta2)*cosine;
    vec2 r=(k-ct)/(k+ct);
    r*=r;
    float tau=exp(-extinction*index/ct);
    vec2 t=(1.-r)*(1.-r)*tau/(1.-r*r*tau*tau);
    return vec2(dot(r+r*tau*t,vec2(.5)),dot(t,vec2(.5)));
}
