#ifndef FLY_VALLEY
#define FLY_VALLEY

layout(binding=13) uniform sampler2D valleyCover;

// Broad cover fractions from 6–12 m cells in NAD83 UTM zone 14N.
// The flight frame is along Runway 12. Offset from the atlas centre
// in metres before projection to keep metre-scale detail stable.
vec4 landCover(vec2 p, mat2 footprint, float height) {
    const mat2 utm=mat2(-.65060322,-.75941784,.75941784,-.65060322);
    vec2 metres=utm*p+vec2(-65.1482,207.2032);
    vec2 edge=abs(metres);
    float weight=1.-smoothstep(8000.,9216.,max(edge.x,edge.y));
    // Outside the material survey, limestone uplands are more wooded.
    float forest=smoothstep(18.,115.,height);
    vec4 cover=mix(vec4(.29,.084,0.,.174),vec4(.71,.061,0.,.058),forest);
    if(weight>0.) {
        vec2 uv=.5+(metres+clamp(metres,-3072.,3072.))/24576.;
        vec2 scale=(2.-step(vec2(3072.),edge))/24576.;
        mat2 axes=utm*footprint;
        vec4 field=textureGrad(valleyCover,uv,scale*axes[0],scale*axes[1]);
        cover=mix(cover,field,weight);
    }
    return cover;
}

// A footprint can contain several surface types. Retain the five
// fractional areas through mip filtering and light them in the game.
vec3 valleySoil(vec4 field) {
    float dry=max(0.,1.-dot(field,vec4(1.)));
    return field.x*vec3(.064,.102,.059)+field.y*vec3(.456,.432,.410)
          +field.z*vec3(.033,.077,.064)+field.w*vec3(.168,.271,.109)
          +dry*vec3(.309,.306,.185);
}

// An unobstructed ray below the local horizontal can reach ground
// past the last grid cell. Continue from that point along the tangent
// to a spherical Earth. Use its short chord to integrate the air path.
float distantGround(vec3 dir){
    vec2 gap=.5*farSpan+sign(dir.xy)*(farMin+.5*farSpan-observer.xy);
    vec2 until=gap/max(abs(dir.xy),vec2(1.e-6));
    float edge=max(0.,min(until.x,until.y));
    vec3 at=observer.xyz+edge*dir;
    // Estimate the distance beyond the grid with a flat continuation.
    // Measured relief above the regional plane loses half its covariance
    // over about 5 km. Otherwise a single ridge extends to the horizon.
    float rim=groundHeight(at.xy);
    float run=max(0.,at.z-rim)/max(-dir.z,1.e-6);
    vec2 uv=clamp((at.xy-farMin)/farSpan,0.,1.);
    float trend=46.43-dot(2.*uv-1.,vec2(17.36,100.52));
    float height=max(0.,at.z-mix(trend,rim,exp2(-run/5000.)));
    float disc=dir.z*dir.z-2.*height/6371000.;
    if(disc<=0.)return 0.;
    return edge+2.*height/(sqrt(disc)-dir.z);
}
#endif
