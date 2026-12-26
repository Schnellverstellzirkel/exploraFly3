// Three independent response functions probe the effect of normal changes
// across a shutter. The GGX term uses black enamel roughness and is scaled
// and clamped to the reference sheet's UNORM range.
vec3 bladeResponse(vec3 n,vec3 view,vec3 light) {
    float nv=clamp(dot(n,view),.001,1.);
    float nl=max(0.,dot(n,light));
    vec3 h=normalize(view+light);
    float nh=max(0.,dot(n,h));
    float vh=clamp(dot(view,h),0.,1.);
    const float a=.43*.43, a2=a*a;
    float den=1.+nh*nh*(a2-1.);
    float d=a2/(3.141592654*den*den);
    float g=.5/max(.000001,nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
    float f=.042+.958*pow(1.-vh,5.);
    return vec3(nl,min(1.,4.*nl*d*g*f),pow(1.-nv,5.));
}
