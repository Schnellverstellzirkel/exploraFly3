// The same chart also feeds flight collision. Store the bed separately
// from the cap height so all pieces shrink about their shared support.
struct Block {
    uvec2 bin;
    float bed,width;
    uvec4 data;
};
layout(std430,binding=9) readonly buffer Banks {Block banks[];};

void bankBlock(uint i) {
    Block b=banks[i];
    vec2 p=vec2(ivec2(b.bin)-eye.index)*(1./512.)+eye.residual;
    vec3 base=vec3(p,b.bed-grid.eye.z-dropAt(p));
    float reach=min(limits.x,165.*b.width);
    float fade=1.-smoothstep(.72,1.,length(base)/reach);
    if(fade<.001)return;
    uint packed=(b.data.x>>24u)|((b.data.y>>16u)&65280u)|((b.data.w<<8u)&0xff0000u);
    vec3 delta=unpackSnorm4x8(packed).xyz*(b.width*fade);
    vec3 root=base+delta;
    float width=b.width*fade*(float(b.data.w&255u)*(1./255.));
    if(outside(root,2.1*width))return;
    vec2 cell=gridPoint(grid,root.xy);
    float h=b.bed+delta.z;
    vec4 survey=landSurvey(cell,regionAt(cell));
    vec4 shape=textureLod(climate,gridUv(grid,cell),0.);
    vec3 n=normalize(unpackSnorm4x8(b.data.y).xyz);
    float sky=shape.b;
    float beam=groundLight(occlusion,cell)*cloudLight(p,h);
    vec3 diffuse=cloudAmbient(p,h)*(vec3(.155,.14,.12)+vec3(.66,.83,1.08)*sky);
    float groundSun=beam*max(0.,dot(n,sun.xyz))*direct.g*.318309886;
    float fraction=groundSun/max(.0001,diffuse.g+groundSun);
    // Retain part of the survey response at the water's edge where the
    // mixed 10 m sample can be much darker than the exposed rock.
    float green=clamp((survey.r-.08)/.76,0.,1.);
    float relative=clamp(.4*survey.a*survey.a/mix(.13,.056,green),.46,1.68);
    float reflection=mix(1.,relative,.37)*mix(.917,1.148,smoothstep(.13,.79,shape.a));
    uvec4 data=b.data;
    data.x=(data.x&0xffffffu)|(packSnorm4x8(vec4(0.,0.,0.,sky))&0xff000000u);
    data.y=(data.y&0xffffffu)|(packSnorm4x8(vec4(0.,0.,0.,beam))&0xff000000u);
    float line=float((data.w>>16u)&2047u)+128.*delta.z;
    data.w=(data.w&0xf8000000u)|(uint(clamp(line+.5,0.,2047.))<<16u)|
           packUnorm4x8(vec4(reflection*.5,fraction,0.,0.));
    uint dst=atomicAdd(count,1u);
    atomicAdd(contacts,1u);
    clasts[dst]=Clast(vec4(root,width),data);
}
