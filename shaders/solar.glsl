#ifndef FLY_SOLAR
#define FLY_SOLAR
const float solarRange=512.;
vec2 solarCoord(vec3 p,vec3 sun,vec4 plane){
    return (p.xy-sun.xy*(p.z/sun.z)-plane.xy)*plane.z;
}
#ifdef SOLAR_CAPTURE
layout(push_constant) uniform Solar {
    vec4 light;
    vec4 plane;
    vec4 lattice;
    vec4 origin;
    vec4 pageU,pageV,tile;
};
vec4 lightSpace(vec3 p){
    return vec4(2.*solarCoord(p,light.xyz,plane),.375+p.z/solarRange,1.);
}
#else
layout(binding=7) uniform sampler2D solarDepth;

// Four depth tests at their own intersections with the receiver plane.
// Along each light ray x=q+z*L.xy/L.z, so dz/dq=-n.xy*L.z/dot(n,L).
// Correcting the samples avoids lifting contact shadows off a lit slope.
float beamVisibility(vec3 p,vec3 n,float bias){
    vec2 uv=solarCoord(p,sunlight.xyz,solarPlane);
    float edge=max(abs(uv.x),abs(uv.y));
    if(edge>=.5)return 1.;
    uv+=.5;
    vec2 cell=uv*vec2(textureSize(solarDepth,0))-.5;
    vec2 f=fract(cell);
    vec2 slope=n.xy*(sunlight.z/max(.035,dot(n,sunlight.xyz)))*solarPlane.w;
    // Gather order is (0,1), (1,1), (1,0), (0,0).
    vec2 quad=(floor(cell)+1.)/vec2(textureSize(solarDepth,0));
    vec4 z=(textureGather(solarDepth,quad)-.375)*solarRange;
    vec4 dz=z-(p.z+dot(f,slope))+vec4(slope.y,slope.x+slope.y,slope.x,0.);
    vec4 visible=1.-smoothstep(vec4(.5*bias),vec4(bias),dz);
    float transmission=mix(mix(visible.w,visible.z,f.x),mix(visible.x,visible.y,f.x),f.y);
    return mix(transmission,1.,smoothstep(.475,.5,edge));
}
#endif
#endif
