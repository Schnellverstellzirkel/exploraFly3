// Match crownShadow along the incident sunlight path. Start beyond
// the emitting leaf cluster to exclude its own statistical opacity.
float thicketBeam(vec3 p,vec3 ray,uint first,uint emitting) {
    float z=abs(ray.z);
    const vec3 scale=heathRadii.x/heathRadii;
    ray*=scale;
    float inv=inversesqrt(dot(ray,ray));
    ray*=inv;
    float path=0.;
    for(uint i=0u;i<6u;++i) {
        vec3 q=(centres[first+i].xyz-p)*scale;
        float b=dot(ray,q);
        float span=sqrt(max(0.,heathRadii.x*heathRadii.x-dot(q,q)+b*b));
        if(i==emitting)b-=.124*z;
        path+=max(0.,b+span)-max(0.,b-span);
    }
    return exp2(-heathDensity(z)*path*inv);
}
