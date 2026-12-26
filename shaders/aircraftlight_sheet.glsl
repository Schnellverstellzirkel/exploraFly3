// Both faces of a homogeneous sheet, averaged after the internal bounces.
// Absorption grows with the length of the path in the refracted material.
vec2 canopySheet(float cosine,bool laminated) {
    float index=laminated?1.52:1.49;
    float extinction=laminated?.044:.011;
    float eta2=index*index;
    float ct=sqrt(eta2-1.+cosine*cosine);
    vec2 k=vec2(1.,eta2)*cosine;
    vec2 r=(k-ct)/(k+ct);
    r*=r;
    float tau=exp(-extinction*index/ct);
    vec2 t=(1.-r)*(1.-r)*tau/(1.-r*r*tau*tau);
    return vec2(dot(r+r*tau*t,vec2(.5)),dot(t,vec2(.5)));
}
