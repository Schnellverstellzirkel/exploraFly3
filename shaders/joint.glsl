layout(binding=JOINT_BINDING) uniform sampler2D slips;
float slip(float q,float z,int k) {
    vec2 t=k==0 ? vec2(q+.052407779*z,.787*z-.616*q) :
                  vec2(q+.140540835*z,.898794046*z-.433854129*q);
    float a=textureLod(slips,(t+.5)*(1./256.),0.)[k];
    float b=textureLod(slips,(5.17*t+.5)*(1./256.),0.)[k];
    float c=textureLod(slips,(26.87*t+.5)*(1./256.),0.)[k];
    return 4.*dot(detail.xyz,vec3(a,b,c));
}
vec2 warp(vec3 p,float w){
    const vec2 u=vec2(.139173101, .990268069),v=vec2(-.933580426,-.358367950);
    vec2 cell=mod(grid.anchor.xy,4096.)-2048.;
    vec2 xy=cell*grid.eye.w+grid.eye.xy+p.xy;
    float a=dot(u,xy), b=dot(v,xy);
    float dv=w*slip(a,p.z,0);
    float du=w*slip(b+dv,p.z,1);
    return (vec2(v.y,-v.x)*du+vec2(-u.y,u.x)*dv)/(u.x*v.y-u.y*v.x);
}
