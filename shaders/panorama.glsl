// Two overlapping paraboloids. Half maps have 11 texels of equatorial
// padding at width 128, which supplies a halo for the full 8x8 filter.
const float probeScale=.82;
vec3 probeRay(vec2 texel){
    vec2 p=vec2(4.*texel.x-(texel.x>=.5?3.:1.),2.*texel.y-1.)/probeScale;
    float q=dot(p,p);
    float h=texel.x>=.5?-1.:1.;
    return vec3(2.*p,h*(1.-q))/(1.+q);
}
vec2 probeUv(vec3 dir,float face){
    vec2 p=dir.xy*(probeScale/max(.5,1.+dir.z*face));
    return vec2((face>0.?.25:.75)+.25*p.x,.5+.5*p.y);
}
vec3 exteriorRadiance(sampler2D probe,vec3 r,float rough){
    float z=abs(r.z);
    float face=r.z<0.?-1.:1.;
    // A small angular patch maps conformally to the tangent plane.
    // Approximate the half-width of the reflected Smith-GGX lobe.
    float w=rough*rough*float(textureSize(probe,0).y)*probeScale/(1.+z);
    float lod=clamp(log2(max(1.,1.43*w)),0.,3.);
    vec3 outLight=textureLod(probe,probeUv(r,face),lod).rgb;
    if(z<.065){
        vec3 alternate=textureLod(probe,probeUv(r,-face),lod).rgb;
        outLight=mix(alternate,outLight,.5+.5*smoothstep(0.,.065,z));
    }
    return outLight;
}
