// Linear surface-gradient moments, filtered before constructing a new
// normal. A scalar second moment also keeps the two mip levels coherent.
layout(binding=7) uniform sampler2D finishMap;

void applyPaint(inout vec3 base,inout float rough,inout vec3 n,vec3 p,vec3 localN){
    // All three faces share one field. Blend gradients in object space,
    // then project onto the tangent plane once. No seams at UV poles.
    p*=.63;
    vec3 dpdx=dFdx(p),dpdy=dFdy(p);
    vec3 weight=localN*localN;
    weight*=weight;
    weight*=weight;
    weight/=dot(weight,vec3(1));
    vec4 x=vec4(0),y=vec4(0),z=vec4(0);
    if(weight.x>.0002)x=textureGrad(finishMap,p.yz,dpdx.yz,dpdy.yz)*255.;
    if(weight.y>.0002)y=textureGrad(finishMap,p.zx,dpdx.zx,dpdy.zx)*255.;
    if(weight.z>.0002)z=textureGrad(finishMap,p.xy,dpdx.xy,dpdy.xy)*255.;
    vec2 syz=weight.x*(x.rg-128.);
    vec2 szx=weight.y*(y.rg-128.);
    vec2 sxy=weight.z*(z.rg-128.);
    vec3 slope=vec3(szx.y+sxy.x,syz.x+sxy.y,syz.y+szx.x)/560.;
    slope-=localN*dot(localN,slope);
    n=normalize(n+bodyAxes()*slope);
    vec2 response=weight.x*x.ba+weight.y*y.ba+weight.z*z.ba;
    float ratio=response.x/128.;
    base*=ratio*ratio;
    float a=rough*rough;
    const float ref=.35*.35;
    float a2=a*a+response.y/3200.-ref*ref-dot(slope,slope);
    rough=sqrt(sqrt(clamp(a2,.0016,1.)));
}
