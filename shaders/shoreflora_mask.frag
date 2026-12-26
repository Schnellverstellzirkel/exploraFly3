#version 460
layout(binding=3) uniform sampler2D branchAtlas;
layout(location=0) in vec3 tex;
layout(location=0) out vec4 result;

void main() {
    float a=texture(branchAtlas,tex.xy).a;
    // Source-over on R8 accumulates 1-product(1-alpha) for each ray.
    float opacity=tex.z<0.?1.:smoothstep(.325,.675,a);
    result=vec4(1.,0.,0.,opacity);
}
