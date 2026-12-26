float cloudPotential(vec3 uv){
    // Different streets of cumuli share a condensation level. Convection
    // and entrainment vary from one patch to the next.
    float h=uv.z;
    vec3 p=vec3(uv.xy,h/16.);
    vec4 climate=textureLod(eddies,vec3(p.xy,.15),0.);
    vec4 cell=textureLod(eddies,p*vec3(2.,2.,.7)+vec3(0.,0.,.39),0.);
    vec3 wind=vec3(.009,.004,0.);
    vec3 q=p-h*wind+.01*(cell.gba-.5);
    vec4 cloud=textureLod(eddies,q*vec3(4.,4.,2.8),0.);
    vec4 puff=textureLod(eddies,q*8.+.06*(cloud.gba-.5),0.);
    vec4 tuft=textureLod(eddies,q*16.+.06*(puff.gba-.5),0.);
    float base=.09+.055*(climate.g-.5)+.07*(cell.g-.5);
    float humid=.32*(climate.b-.5)+.4*(cell.b-.5)+.44*(cloud.r-.39)
               +.19*(puff.r-.39)+.11*(tuft.r-.39);
    float head=.6+.35*(climate.a-.5)+.3*(cell.a-.5);
    float t=(h-base-.07)/head;
    float profile=humid+offset-.21*t*t;
    profile=min(profile,(h-base)*3.3+.12*(puff.b-.5)+.08*(tuft.b-.5));
    profile=min(profile,(.96-h)*2.);
    return (128.+profile*(120./.13))/255.;
}
