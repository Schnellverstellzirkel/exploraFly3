// Rear-facing convex glass, in local aircraft metres. The projected
// image stores reflected directions, independent of observer heading.
layout(std140,binding=12) uniform RearView {
    vec4 centre;
    vec4 side;
    vec4 ahead;
    vec4 up;
    vec4 clip;
    vec4 sphere;
    vec4 eye;
} rear;

vec2 rearImage(vec3 direction) {
    return vec2(dot(direction,rear.side.xyz),-dot(direction,rear.up.xyz));
}

#ifdef REFLECTED_PASS
// Fermat's path between observer and scene. The reflection point
// belongs to their plane through the centre of curvature. Seed it
// with the linear camera's sphere intersection, then solve the
// stationary optical path in that plane with two Newton steps.
vec3 rearDirection(vec3 point,vec3 initial){
    vec3 d=normalize(initial),m=rear.centre.xyz-rear.sphere.xyz;
    float h=dot(d,m);
    float radius=rear.sphere.w;
    vec3 n=m+(sqrt(max(0.,h*h+radius*radius-dot(m,m)))-h)*d;
    vec3 e=rear.eye.xyz-rear.sphere.xyz;
    vec3 x=point-rear.sphere.xyz;
    vec3 axis=cross(e,x);
    axis*=inversesqrt(max(1.e-16,dot(axis,axis)));
    n=normalize(n-dot(n,axis)*axis);
    for(int i=0;i<2;++i){
        vec3 t=cross(axis,n),v=e-radius*n;
        d=x-radius*n;
        float a=inversesqrt(max(1.e-10,dot(v,v)));
        float b=inversesqrt(max(1.e-10,dot(d,d)));
        v*=a;
        d*=b;
        float vt=dot(t,v),dt=dot(t,d);
        float curvature=dot(n,v+d)+radius*((1.-vt*vt)*a+(1.-dt*dt)*b);
        n=normalize(n+((vt+dt)/max(.001,curvature))*t);
    }
    return x-radius*n;
}

vec4 rearProject(vec3 point) {
    vec3 q=point-rear.centre.xyz;
    float z=dot(rear.ahead.xyz,q);
    vec2 p=rearImage(q);
    float plane=dot(rear.clip,vec4(point,1.));
    if(plane>0. && z>0. && z*z>.36*dot(q,q)) {
        vec3 corrected=rearDirection(point,q);
        p=rearImage(corrected)*(z/max(.001,dot(rear.ahead.xyz,corrected)));
    }
    // Oblique near clipping excludes the mirror and its mounting plate.
    return vec4(p,z-.45*plane,z);
}
#else
layout(binding=13) uniform sampler2D reflectedCraft;
vec3 mirrorLight(vec3 reflected,vec3 skyLight) {
    vec3 d=transpose(bodyAxes())*reflected;
    vec2 uv=.5+.5*rearImage(d)/max(.001,dot(d,rear.ahead.xyz));
    vec2 scale=vec2(rear.side.w,rear.up.w);
    vec2 edge=.5/vec2(textureSize(reflectedCraft,0));
    vec4 layer=textureLod(reflectedCraft,clamp(uv*scale,edge,scale-edge),0.);
    return rear.ahead.w>.5?layer.rgb:layer.rgb+(1.-layer.a)*skyLight;
}
#endif
