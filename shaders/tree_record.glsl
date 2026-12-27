struct Tree { vec3 base; float height, radius; uint seed; };
Tree unpackTree(uvec4 t,vec3 offset){
    vec2 xy=vec2(t.x&65535u,t.x>>16)*(1./16.);
    vec3 base=vec3(xy,uintBitsToFloat(t.z))+offset;
    return Tree(base,float(t.y&65535u)/256.,float(t.y>>16)/256.,t.w);
}
