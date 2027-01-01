// The atlas integrates self-shadow. When sampling the stand's directional
// depth, compare with an estimated exit from this tree's nominal cylinder
// to avoid counting its main mass as another blocker.
layout(binding=14) uniform sampler2D crownMap;
float crownBeam(vec3 pos,vec2 rh,BoughHit hit,vec3 L,float fallback){
    if(groveCentre.w<=0.||sun.z<=.01)return fallback;
    vec3 d=pos-groveCentre.xyz;
    vec2 ndc=vec2(dot(groveX.xyz,d),dot(groveY.xyz,d));
    float border=max(abs(ndc.x),abs(ndc.y));
    if(border>=.97)return fallback;
    vec2 xy=mix(boughEye.xy,boughCrown.xy,hit.factor);
    float a=max(1e-5,dot(sun.xy,sun.xy));
    float b=dot(xy,L.xy);
    float c=dot(xy,xy)-1.;
    float side=rh.x*(sqrt(max(0.,b*b-a*c))-b)/a;
    float top=.5*rh.y*(1.04-hit.z)/sun.z;
    float z=.5+(dot(d,sun.xyz)+max(0.,min(side,top)))*groveX.w;
    float w=(1.-smoothstep(.82,.97,border))*(1.-smoothstep(.42,.48,abs(z-.5)));
    if(w<=0.)return fallback;
    vec2 uv=ndc*.5+.5;
    vec4 depth=textureGather(crownMap,uv);
    vec4 blocked=smoothstep(vec4(.15),vec4(.85),(depth-z)/groveX.w);
    vec2 f=fract(uv*vec2(textureSize(crownMap,0))-.5);
    vec2 rows=mix(blocked.wx,blocked.zy,f.x);
    return mix(fallback,1.-mix(rows.x,rows.y,f.y),w);
}

void crownLight(inout Botanical b,vec3 pos,vec2 rh,BoughHit hit,float density,
                float relativeHeight,vec3 L,vec3 V){
    // Optical depth from the hit height and neighbouring crown layer.
    // See the held-out Olden plots in research/branches/atlas/windows.md.
    float t=clamp(.5+.5*hit.z,0.,1.);
    float path=density*max(0.,1.37585+t*(-1.31765+.40899*t+relativeHeight*(-.27435+.03471*t)));
    float mu=max(0.,L.z);
    // Beam, and the same exponential averaged over the sky hemisphere.
    vec2 gap=exp2(-path*vec2(1.442695/max(.25,mu),2.03741+.85659/(path+.22449)));
    vec3 delta=L-V;
    float d2=dot(delta,delta);
    // A visible hit has an open path toward V. Condition both apertures
    // on that path, including the angular integral of the overlap.
    vec2 overlap=vec2(.06461/(.06461+d2),.066899+.054982*V.z);
    float openSide=max(0.,.61304*(1.-max(V.z,.25))-.02185);
    gap=mix(gap,vec2(1.),mix(openSide*sqrt(gap),vec2(1.),overlap));
    gap.x=crownBeam(pos,rh,hit,L,gap.x);
    vec3 reflection,transmission;
    botanicalMaterial((boughPack.x>>18)&3u,reflection,transmission);
    // An intercepted direct ray can illuminate our clump diffusely.
    // The lower-hemisphere integral of botanicalPhase at incidence mu.
    vec3 d=.5*(reflection+transmission);
    vec3 a=(1./3.)*(reflection-transmission);
    b.beam=b.beam*gap.x+b.sky*(d-a*mu)*(mu*(1.-gap.x));
    b.sky*=mix(d-.5*a,vec3(1.),gap.y);
}
