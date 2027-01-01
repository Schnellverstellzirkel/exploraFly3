#ifndef FLY_BRANCH_ACCESS
#define FLY_BRANCH_ACCESS
// A 16 m half extent leaves at least 2 m for cache motion and 0.25 m
// for the filter. Hand off in eye distance, independent of the cache key.
float branchWeight(vec3 relative){
    if(standBeam.w<=0.)return 0.;
    return 1.-smoothstep(8.*8.,13.75*13.75,dot(relative,relative));
}
#endif
