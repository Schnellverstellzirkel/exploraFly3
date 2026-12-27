// A joint is a V-shaped cut with a weathered lip. Resolve its two walls
// separately, then integrate them together as the pixel grows. A light ray
// from the floor clears the lip when its rise exceeds the remaining depth.
void rockJoint(vec3 p,vec3 macro,vec3 axis,float span,float warp,float width,
               float depth,float pixel,inout vec3 slope,inout vec2 light){
    vec3 tangent=axis-macro*dot(macro,axis);
    float phase=dot(axis,p)/span+warp;
    float x=(fract(phase+.5)-.5)*span;
    float reach=width+.65*pixel;
    float resolved=width/reach*smoothstep(0.,.04,depth);
    float wall=1.-smoothstep(.0,reach,abs(x));
    float face=x/reach;
    slope-=tangent*(depth/width)*4.*face*wall*resolved;
    float across=dot(tangent,sun.xyz);
    float rise=max(.0,dot(macro,sun.xyz));
    float run=max(.0,width-sign(across)*x);
    float blocked=depth*wall*abs(across)-run*rise;
    float penumbra=.04*width+.45*pixel;
    light.x*=1.-resolved*wall*smoothstep(-penumbra,penumbra,blocked);
    light.y*=1.-.56*resolved*wall;
}

vec2 bedrock(vec3 p,vec3 macro,vec3 deform,float pixel,float exposure,inout vec3 normal){
    vec2 light=vec2(1.);
    float weight=exposure*smoothstep(.57,.81,macro.z)*(1.-smoothstep(1.2,4.,pixel));
    if(weight<=0.)return light;
    vec3 slope=vec3(0.);
    // The survey frame fixes strike and dip across triangle boundaries.
    // Long joints survive beyond the resolution of the shorter cross cuts.
    vec3 q=p*geologyFrame;
    vec4 chip=textureLod(geologyLayers,q.xy/47.,log2(max(.01,1024.*pixel/47.)));
    float fault=dot(deform,vec3(.54,.24,-.31));
    float grain=chip.a-.5;
    float fracture=smoothstep(-.23,.16,fault+.5*grain);
    rockJoint(p,macro,geologyAxis,16.3,fault+.017*grain,.62,.49,pixel,slope,light);
    rockJoint(p,macro,geologyStrike,7.7,.28*deform.z-.53*deform.y+.03*grain,
              .21,.08+.18*fracture,pixel,slope,light);
    if(pixel<.65){
        float fine=1.-smoothstep(.12,.65,pixel);
        rockJoint(p,macro,geologyAxis,2.13,2.7*fault+.086*grain,.062,
                  .075*fine*fracture,pixel,slope,light);
        vec3 chips=geologyFrame*vec3(chip.rg-.5,0.);
        slope+=(chips-macro*dot(chips,macro))*(.53+fracture)*fine;
    }
    normal=normalize(normal+slope*weight);
    return mix(vec2(1.),light,weight);
}
