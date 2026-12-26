// Directional transmission beneath resolved tree crowns. The snapped light
// projection remains fixed between updates. Ground-stand BRDF transition is
// decoupled from shadow-map coverage so tree shadows project cleanly across
// the full altitude-adaptive orthographic volume and hand off seamlessly into
// analytical directional canopy shadows beyond groveMap's border.
layout(binding=31) uniform sampler2D groveMap;

// Radial exposure of the real forest floor beneath resolved near/mid trees
// before the macro stand BRF (botanicsForest) takes over at longer range.
float groveWeight(vec3 point) {
    return groveCentre.w*(1.-smoothstep(160.,480.,length(point)));
}

float groveBlocker(vec2 uv,float z,float lo,float hi) {
    vec2 w=fract(uv*vec2(textureSize(groveMap,0))-.5);
    vec4 depth=textureGather(groveMap,uv);
    vec4 inside=step(vec4(.00001),depth)*smoothstep(vec4(z+lo),vec4(z+hi),depth);
    vec2 row=mix(inside.wx,inside.zy,w.x);
    return mix(row.x,row.y,w.y);
}

// Evaluate directional tree transmittance from groveMap using 4 rotated-grid
// bilinear textureGather taps (16 depth comparisons) with slope-aware normal
// offset and metric depth bias. Outputs smooth spatial coverage in [0,1] for
// seamless blending with mid/far analytical canopy shadows.
float groveSun(vec3 point,vec3 macro,out float coverage) {
    coverage=0.;
    if(groveCentre.w<=0.)return 1.;
    float invHalfExtent=length(groveX.xyz);
    if(invHalfExtent<=0.)return 1.;
    float texelWorld=(2.*groveY.w)/invHalfExtent;
    float ndl=max(0.,dot(macro,sun.xyz));
    float slope=sqrt(max(0.,1.-ndl*ndl));
    vec3 samplePoint=point+macro*(.28*texelWorld*slope);
    vec3 d=samplePoint-groveCentre.xyz;
    vec2 ndc=vec2(dot(groveX.xyz,d),dot(groveY.xyz,d));
    float edgeXY=max(abs(ndc.x),abs(ndc.y));
    if(edgeXY>=.975)return 1.;
    float z=.5+dot(d,sun.xyz)*groveX.w;
    if(z<=.015||z>=.985)return 1.;
    float wXY=1.-smoothstep(.80,.97,edgeXY);
    float wZ=smoothstep(.02,.08,z)*(1.-smoothstep(.92,.98,z));
    coverage=groveCentre.w*wXY*wZ;
    if(coverage<=0.)return 1.;
    vec2 uv=ndc*.5+.5;
    float lo=max(.18,.45*texelWorld)*groveX.w;
    float hi=max(.55,1.35*texelWorld)*groveX.w;
    vec2 o=(groveY.w*1.10)*vec2(.86,.36);
    float blocked=groveBlocker(uv+o,z,lo,hi)+groveBlocker(uv-o,z,lo,hi);
    o=vec2(-o.y,o.x);
    blocked+=groveBlocker(uv+o,z,lo,hi)+groveBlocker(uv-o,z,lo,hi);
    // Foliage transmits a small fraction of direct light even inside dense crowns.
    return 1.-(.90*.25)*blocked;
}
