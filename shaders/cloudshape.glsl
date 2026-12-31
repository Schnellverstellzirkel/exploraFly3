// Advected air parcels. The broad humid field controls grouping.
// The local lifting condensation level and stability determine whether
// a patch spreads under the inversion or grows into detached turrets.
float cloudPotential(vec3 uv){
    float h=uv.z;
    vec3 p=vec3(uv.xy,h/16.);
    vec4 climate=textureLod(eddies,vec3(p.xy,.15),0.);
    vec4 cell=textureLod(eddies,p*vec3(2.,2.,.7)+vec3(0.,0.,.39),0.);
    float lift=smoothstep(.19,.81,.62*climate.a+.38*cell.a);
    float base=.143+.145*(climate.g-.5)+.058*(cell.g-.5);
    float above=h-base;
    vec3 shear=vec3(.019,.007,0.)*(1.2-.55*lift);
    vec3 q=p-above*shear+.014*(cell.gba-.5);
    // Flatten the largest eddies in stable air. The two smaller billow
    // octaves keep their radius as the rising head entrains dry air.
    vec4 cloud=textureLod(eddies,q*vec3(4.,4.,5.2-2.8*lift),0.);
    vec4 puff=textureLod(eddies,q*8.+.080*(cloud.gba-.5),0.);
    vec4 tuft=textureLod(eddies,q*16.+.080*(puff.gba-.5),0.);
    float humid=.40*(climate.b-.5)+.27*(cell.b-.5)+.39*(cloud.r-.39)
               +.22*(puff.r-.39)+.13*(tuft.r-.39);
    float head=.32+.48*lift;
    float t=(above-.04-.115*lift)/head;
    // Match the cover convention in Clouds::saturation to this field.
    // Isolated cells need a slightly wetter threshold than a full deck.
    float sparse=clamp(-offset-.042,0.,.33);
    float profile=humid+(offset-.0165+.78*sparse*sparse)-.21*t*t;
    // Condensate builds gradually above the local base. Dry tongues
    // penetrate the underside where parcels detrain at the margins.
    profile=min(profile,above*1.52+.13*(puff.b-.5)+.10*(tuft.b-.5));
    profile=min(profile,min((.96-h)*1.6,(h-.033)*3.));
    return (128.+profile*(120./.13))/255.;
}
