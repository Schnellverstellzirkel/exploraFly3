#ifndef FLY_CLOUD_DETAIL
#define FLY_CLOUD_DETAIL
// Quartic log odds for the CDF of the filtered, advected billow field.
float cloudQuantile(float x) {
    float z=(((26.031*x-75.0785)*x+69.1642)*x-40.3498)*x+8.92025;
    return 1./(1.+exp2(z));
}
// A symmetric transition in uniform rank has mean c, provided it
// fits inside [0,1]. Fade its contrast to zero at either end. The
// conditional mean remains the coarse water content at every density.
float cloudDetail(vec3 uv,float density,float footprint) {
    const float w=.36;
    float contrast=min(1.,min(density,1.-density)/w);
    if(footprint<80.&&density<1.){
        float c=clamp(density,w,1.-w);
        vec3 p=vec3(mat2(19.,25.,-25.,19.)*uv.xy,uv.z*sqrt(986.)/16.);
        float u=cloudQuantile(textureLod(eddies,p,0.).r);
        float fine=smoothstep(-w,w,c+u-1.);
        float keep=1.-smoothstep(0.,80.,footprint);
        density+=keep*contrast*(fine-c);
    }
    return clamp(density,0.,1.);
}
#endif
