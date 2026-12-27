// Sample the tile in a 3D frame shared by the root and the trunk.
// Physical derivatives are taken before wrapping across the atlas gutter.
vec3 plate(vec2 uv,vec2 origin,float level) {
    return textureLod(strips,origin+fract(uv)*.21875,level).rgb*2.;
}
vec3 barkAt(vec3 p,vec3 n,vec2 origin, float lod) {
    vec3 a=n*n;
    a*=a;
    a/=dot(a,vec3(1));
    return a.x*plate(p.yz,origin,lod)+a.y*plate(p.xz,origin,lod)+a.z*plate(p.xy,origin,lod);
}

vec4 trunkResponse(vec3 p,vec3 n,vec4 terms,float pitch) {
    int species=int(round(-2.-terms.z));
    vec3 scale=species==2?vec3(1.63,1.63,1.79):vec3(2.14,2.14,1.18);
    float mip=clamp(log2(max(.01,317.*pitch)),0.,4.);
    vec2 origin=vec2(float(species)*.25+.015625,.765625);
    n=normalize(n);
    vec3 bark=barkAt(p*scale,n,origin,mip);
    vec3 chips=barkAt((p+vec3(.075,.29,.061))*scale*3.1,n,origin,min(4.,mip+1.6));
    bark*=max(vec3(.23),.24+.76*chips);
    vec3 albedo=branchBark(species,terms.w,-.8)*bark;
    float beam=terms.x*max(0.,dot(n,sun.xyz));
    float sky=terms.y*(.54+.43*n.z);
    return vec4(packFoliage(albedo*beam),packFoliage(albedo*sky));
}
