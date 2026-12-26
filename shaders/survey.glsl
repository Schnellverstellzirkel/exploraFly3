#ifdef MIRRORED
layout(binding=14) uniform sampler2D vegetation;
#else
layout(binding=17) uniform sampler2D vegetation;
#endif

// Sample centres lie between height vertices. A single loaded island takes
// the whole resource. With both, the southern half stores FJORD.
vec4 landSurvey(vec2 cell,int region) {
    vec2 local=clamp(mod(cell,4096.),.5,4095.5);
    float span=float(textureSize(vegetation,0).y);
    float upper=float(region)*max(span-4096.,0.);
    return textureLod(vegetation,vec2(local.x/4096.,(local.y+upper)/span),0.);
}
