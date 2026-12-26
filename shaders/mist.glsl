const float volumeRange=64000.;
vec3 travel(sampler3D scatter,sampler3D through,vec2 uv,float distance,vec3 surface) {
    float depth=textureSize(scatter,0).z;
    float z=(.5+(depth-1.)*sqrt(clamp(distance/volumeRange,0.,1.)))/depth;
    vec3 pointer=vec3(uv,z);
    return textureLod(scatter,pointer,0.).rgb+surface*textureLod(through,pointer,0.).rgb;
}
