#include "duff.glsl"
layout(binding=33) uniform sampler2D duffTexture;

vec4 detritus(ivec2 cell,vec2 uv,float mip) {
    vec2 phase=shift(cell);
    vec2 rot=phase*2.-1.;
    rot*=inversesqrt(max(1.e-8,dot(rot,rot)));
    mat2 axes=mat2(rot,vec2(-rot.y,rot.x));
    vec4 moment=textureLod(duffTexture,axes*uv+phase,mip)-vec4(128.,128.,129.,46.)/255.;
    moment.rg=moment.rg*axes;
    return moment;
}
vec4 mineralLayer(vec2 relative,float mip) {
    // Exact 125:128 factor and split origin keep the texture phase
    // stable when the nearest ten-metre survey node changes.
    vec2 pivot=grid.anchor.xy*(grid.eye.w*(125./128.));
    vec2 p=fract(pivot)+(relative+grid.eye.xy)*(125./128.);
    vec2 r=fract(p);
    ivec2 i=ivec2(floor(pivot)+floor(p));
    bool top=r.x+r.y>1.;
    vec2 uv=top?1.-r:r;
    vec3 b=vec3(1.-uv.x-uv.y,uv);
    b=b*b*(3.-2.*b);
    b*=inversesqrt(dot(b,b));
    vec4 a=detritus(i+ivec2(top),r-vec2(top),mip);
    vec4 s=detritus(i+ivec2(!top,top),r-vec2(!top,top),mip);
    vec4 t=detritus(i+ivec2(top,!top),r-vec2(top,!top),mip);
    return a*b.x+s*b.y+t*b.z;
}
void forestMaterial(vec3 point,vec2 metres,vec3 macro,float footprint,float damp,
                    inout Geology g,inout vec2 response){
    vec4 field=forestInfluence(point);
    if(field.z+field.w<=.001)return;
    GroundLayer layer=succession(field,metres,macro.z,damp);
    float weight=layer.cover*(1.-g.snow);
    if(weight<=.001)return;
    vec4 m=mineralLayer(point.xy,log2(max(.01,353.55*footprint)));
    float intensity=max(.21,1.+m.b*(255./129.));
    vec3 slope=vec3(m.rg*(1.9/intensity),0.);
    vec3 normal=normalize(macro+slope-macro*dot(macro,slope));
    vec3 wood=vec3(.19057,.11895,.07132);
    vec3 moss=mix(vec3(.08313,.04730,.01211),vec3(.05057,.07179,.00736),layer.green);
    vec3 litter=mix(vec3(.05610,.02692,.02115),wood,clamp(.17+m.a,0.,.9));
    vec3 mat=mix(litter,moss,layer.green);
    mat=mix(mat,vec3(.15625,.13241,.08777),layer.lichen);
    float shade=1.-.75*field.r-.18*field.g;
    g.normal=normalize(mix(g.normal,normal,weight));
    g.albedo=mix(g.albedo,mat*intensity,weight);
    g.specular*=1.-weight;
    response=mix(response,vec2(shade),weight);
}
