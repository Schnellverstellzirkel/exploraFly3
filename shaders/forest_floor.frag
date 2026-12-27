#version 460
layout(location=0) in vec2 local;
layout(location=1) flat in vec3 tree;
layout(location=0) out vec4 signal;
void main(){
    float d=length(local);
    float a=max(.025,tree.y);
    float contact=1.-smoothstep(a*1.35,a*3.35+.19,d);
    float apron=1.-smoothstep(.3*a,tree.x*.78+.52,d);
    float litter=1.-smoothstep(.04,1.79*tree.x+.6,d);
    signal=vec4(contact,apron*apron,.72*litter*(1.-tree.z),.72*litter*tree.z);
}
