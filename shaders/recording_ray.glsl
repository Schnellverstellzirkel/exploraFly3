#ifndef FLY_RECORDING_RAY_GLSL
#define FLY_RECORDING_RAY_GLSL
#include "sensor_scan.glsl"

vec2 limitedShift(vec2 motion,float limit) {
    return motion*inversesqrt(1.+dot(motion,motion)/(limit*limit));
}

// Full frame-to-frame displacement drives picture prediction. Only motion
// during exposure widens the footprint, and only the part left after angular
// stabilization shifts the ray during row readout. All outputs are in
// delivered pixels, pointing from the present image into the previous one.
void recordingMotion(vec2 uv,float depth,vec2 size,vec2 delivery,
                     out vec2 v,out vec2 row,out vec2 radius) {
    v=row=radius=vec2(0.);
    // The swept propellers and analytic coverage already own their timing.
    if(depth==0. || depth<=-65500. || recordingLens.z<=0.)return;
    vec2 centre=uv*size;
    vec4 p=vec4(centre,1.,abs(depth)>=64960.?0.:1./max(.001,abs(depth)));
    vec3 last=depth<0.?vec3(dot(bodyX,p),dot(bodyY,p),dot(bodyZ,p)):
                       vec3(dot(worldX,p),dot(worldY,p),dot(worldZ,p));
    vec2 slope=(uv-.5)*size*(recordingLens.z/size.y);
    float scanTime=sensorPosition(slope).x*sensor.z;
    if(recordingLens.x==0.) {
        // Kerrville's rigid track was fitted with this residual readout.
        if(last.z<=.01)return;
        v=(last.xy/last.z-centre)*delivery/size;
        row=limitedShift(v*scanTime,5.);
        radius=limitedShift(.5*v*sensor.y,4.);
        return;
    }

    // The wide rig receives homogeneous *changes* at the current focal
    // length. Differentiate before dividing. For pure yaw the result is
    // proportional to sin(deltaAngle), even at a grazing edge of the frame.
    vec2 offset=centre-.5*size;
    vec2 scale=delivery/size;
    vec2 shutter=(last.xy-offset*last.z)*scale;
    float zoom=recordingLens.x;
    if(last.z>-.99)
        v=shutter*(zoom/(1.+last.z))+(zoom-1.)*offset*scale;
    // Gyro rectification removes the angular change of a ray at infinity.
    // Keep parallax, independent body motion and the original exposure.
    vec3 relative=depth<0.?last-vec3(dot(worldX.xyz,p.xyz),dot(worldY.xyz,p.xyz),
                                     dot(worldZ.xyz,p.xyz)):
                           vec3(worldX.w,worldY.w,worldZ.w)*p.w;
    float lines=delivery.y*(1./1080.);
    row=limitedShift((relative.xy-offset*relative.z)*scale*scanTime,5.*lines);
    radius=limitedShift(.5*shutter*sensor.y,4.*lines);
}
#endif
