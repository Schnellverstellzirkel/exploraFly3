#ifndef FLY_CLOUD_TRANSMISSION
#define FLY_CLOUD_TRANSMISSION

// Transmission to a shaded surface using the same view-ray optical
// moments and centroids as cloudView. Distances are in metres.
float cloudTransmission(sampler2D layer,vec2 uv,float distanceToHit,float eye,float height){
    if(weather.w<=0.||max(eye,height)<=weather.z)return 1.;
    vec4 cloud=textureLod(layer,uv,0.);
    return cloud.z*distanceToHit>cloud.w?1.-cloud.z:1.;
}
#endif
