struct Tree { vec3 base; float height, radius; uint seed; };
Tree unpackTree(uvec4 t,vec3 offset){
    vec2 xy=vec2(t.x&65535u,t.x>>16)*(1./16.);
    // The survey uses sixteenths of a metre and the wider valley
    // uses eighths. Both share the same 4096 m square centre.
    if((t.y&0x80000000u)!=0u)xy=2.*xy-2048.;
    vec3 base=vec3(xy,uintBitsToFloat(t.z))+offset;
    return Tree(base,float(t.y&65535u)/256.,float((t.y>>16)&32767u)/256.,t.w);
}
