// Keep the full-range numerical probe on the camera's sampling and
// premultiplication convention. Include after air and cloudtrace.
vec2 cloudStride(float cover){
    // Sparse banks contain disproportionately thin edges. Keep the
    // short 22 m stride there and spread samples in denser weather.
    return mix(vec2(22.,.052),vec2(34.,.13),smoothstep(.06,.30,cover));
}

vec4 visibleCloud(sampler3D field,vec3 ray,float h,float limit,vec2 stride,float angle){
    vec4 q=cloudTrace(field,ray,h,limit,stride,vec2(0.),angle);
    // The visibility buffer stores a half-float first moment and the
    // aerial perspective volume stops at 64 km. March past it to avoid
    // cutting a horizontal notch out of the distant bank, but encode
    // only its residual contrast after the extra dry-air path.
    if(q.w>64000.*q.z){
        float distance=q.w/q.z;
        float mid=.5*(64000.+distance);
        float alt=max(0.,(h+ray.z*mid+dropAt(mid*ray.xy))*.001);
        float sigma=rayleigh.g*exp(-alt/8.)+mieLoss*exp(-alt/1.2);
        float contrast=exp(-.001*(distance-64000.)*sigma);
        q.w=64000.*q.z;
        q*=contrast*(1.-smoothstep(cloudFade,cloudLimit,distance));
    }
    return q;
}
