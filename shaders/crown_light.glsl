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
    return mix(fallback,1.-.90*mix(rows.x,rows.y,f.y),w);
}

void crownLight(inout Botanical b,vec3 pos,vec2 rh,BoughHit hit,float cover,
                float relativeHeight,vec3 L,vec3 V){
    // Outside the shadow map use a porous layer above the visible point.
    // The overlap term shares the broad backscatter width of botanicsForest.
    float path=clamp(.95-.5*(1.+hit.z)*relativeHeight,0.,1.);
    vec3 delta=L-V;
    float d2=dot(delta,delta);
    float overlap=.0729/(.0729+d2);
    float beam=mix(1.,exp2(-1.85*path/max(.35,sun.z)),cover*(1.-overlap));
    float sky=mix(1.,.15+.85*exp2(-3.0*path),cover);
    b.beam*=crownBeam(pos,rh,hit,L,beam);
    b.sky*=sky;
}
