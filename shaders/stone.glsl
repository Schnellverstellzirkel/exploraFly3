#ifndef ROCK_INPUT
layout(binding=7) uniform sampler2D stone;
#endif

vec2 shift(ivec2 cell) {
    uvec2 k=uvec2(cell)*uvec2(0x9e3779b9u,0xa84b1c21u);
    k^=k.yx>>13;
    k*=uvec2(0x7feb352du,0x846ca68bu);
    k^=k.yx>>16;
    return vec2(k>>8)*(1./16777216.);
}

// Partition the plane into equilateral triangles in texture space. Adjacent
// triangles agree on both phases along any shared edge. The L2 weights keep
// the second moment roughly stable as independent patches overlap.
vec4 irregular(vec2 uv,float lod) {
    vec2 g=vec2(uv.x-.577350269*uv.y,1.15470054*uv.y)*1.72;
    ivec2 i=ivec2(floor(g));
    vec2 r=fract(g);
    bool top=r.x+r.y>1.;
    if(top)r=1.-r;
    vec3 w=max(vec3(.0),vec3(1.-r.x-r.y,r));
    w=w*w*(3.-2.*w);
    w*=inversesqrt(max(1.e-6,dot(w,w)));
    vec4 a=textureLod(stone,uv+shift(i+ivec2(top)),lod);
    vec4 b=textureLod(stone,uv+shift(i+ivec2(!top,top)),lod);
    vec4 c=textureLod(stone,uv+shift(i+ivec2(top,!top)),lod);
    const vec4 mean=vec4(130,127,126,147)/255.;
    return mean+(a-mean)*w.x+(b-mean)*w.y+(c-mean)*w.z;
}

struct Rock { vec3 slope; float ratio; float relief; };

Rock sampleRock(vec3 p,vec3 n,float span,float footprint,bool vary) {
    vec3 a=n*n;
    a*=a;
    a/=dot(a,vec3(1));
    float lod=log2(max(.01,1024.*footprint/span))-.12;
    vec3 q=p/span;
    vec4 x=vary?irregular(q.yz,lod):textureLod(stone,q.yz,lod);
    vec4 y=vary?irregular(q.xz,lod):textureLod(stone,q.xz,lod);
    vec4 z=vary?irregular(q.xy,lod):textureLod(stone,q.xy,lod);
    const vec2 neutral=vec2(130.,127.)/255.;
    vec3 grad=vec3(0.,x.rg-neutral)*a.x + vec3(y.r-neutral.x,0.,y.g-neutral.y)*a.y
             +vec3(z.rg-neutral,0.)*a.z;
    vec2 sampleBA=x.ba*a.x+y.ba*a.y+z.ba*a.z;
    return Rock(grad*2.,pow(max(.01,sampleBA.x)*(255./128.),2.),sampleBA.y);
}
