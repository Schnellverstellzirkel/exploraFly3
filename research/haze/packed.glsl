// Volume RGB is integrated in-scattering, A is the column length of aerosol
// at its sea-level density. Direct and secondary terms share one profile.
struct PackedPath { vec3 light; vec3 through; };
float ozonePrimitive(float h) {
    float a=clamp(h-10.,0.,15.);
    float b=clamp(h-25.,0.,15.);
    return a*a/30.+b*(1.-b/30.);
}
PackedPath packedLeg(sampler3D volume,vec2 uv,float distance,float range,float eye,float rayZ) {
    float depth=textureSize(volume,0).z;
    float f=clamp(distance/range,0.,1.);
    // The sample radii are quadratic in the slice index. Linear interpolation
    // needs a fraction in distance units, including inside the first slice.
    float p=(depth-1.)*sqrt(f);
    float j=floor(p);
    float slice=j+(p-j)*(p+j)/(2.*j+1.);
    vec4 probe=textureLod(volume,vec3(uv,(.5+slice)/depth),0.);
    float d=f*(range*.001);
    float rise=d*rayZ;
    float curvature=(.5/radius)*(d*d-rise*rise);
    float delta=rise+curvature;
    float average=eye+.5*rise+curvature/3.;
    // The mean exponential along a line is its midpoint times sinh(x)/x,
    // where x is half the altitude difference divided by the scale height.
    float x2=delta*delta*(1./256.);
    float column=d*exp(-average/8.)*(1.+x2*(1./6.+x2/120.));
    vec3 tau=rayleigh*column+mieLoss*probe.a;
    // All sampled terrain, waves and cloud centroids lie below 10 km.
    // The branch is uniform for a given observer.
    if(eye>10.){
        // Shift a linear altitude ramp to the mean of the curved path.
        // Secants integrate the molecular exponential and ozone tent in
        // either direction. Avoid cancellation on near-horizontal legs.
        float dz=abs(delta);
        float ozoneColumn=max(0.,1.-abs(average-25.)/15.);
        if(dz>.02){
            float lo=average-.5*dz;
            float hi=average+.5*dz;
            ozoneColumn=(ozonePrimitive(hi)-ozonePrimitive(lo))/dz;
            if(dz>10.)column=8.*d*(exp(-lo/8.)-exp(-hi/8.))/dz;
        }
        tau=rayleigh*column+ozone*(ozoneColumn*d)+mieLoss*probe.a;
    }
    return PackedPath(probe.rgb,exp(-tau));
}
PackedPath packedPath(sampler3D volume,vec2 uv,float distance,float rayZ) {
    return packedLeg(volume,uv,distance,volumeRange,sun.w,rayZ);
}
PackedPath packedReflection(sampler3D volume,vec2 uv,float distance,vec3 ray) {
    float s=max(0.,(grid.eye.z-options.z)/max(ray.z,.0001));
    if(s>=distance)return PackedPath(vec3(0.),vec3(1.));
    float start=.001*s;
    float angle=start*(1.-ray.z*ray.z)/radius;
    float eye=.001*options.z+.5*start*angle;
    return packedLeg(volume,uv,distance-s,65000.,min(eye,10.),ray.z+angle);
}
