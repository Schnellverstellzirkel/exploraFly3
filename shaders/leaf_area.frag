#version 460
layout(location=0) flat in vec4 geometry;
layout(location=1) in vec2 local;
layout(location=0) out float density;

void main(){
    vec3 d=vec3(local,dot(local,geometry.xy));
    float dist=dot(d,d);
    float inv=inversesqrt(geometry.z+dist);
    float fade=1.-smoothstep(4.*geometry.z,9.*geometry.z,dist);
    density=geometry.w*inv*inv*inv*fade;
}
