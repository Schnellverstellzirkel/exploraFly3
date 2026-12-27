#ifndef SENSOR_SCAN_GLSL
#define SENSOR_SCAN_GLSL
// Rectilinear ray slopes (right, down) -> positions on the physical
// sensor, in units of focal length. Match atan(r)/r to second order.
// The radial map stays monotonic and bounded even in a very wide view.
vec2 sensorPosition(vec2 t) {
    return t*inversesqrt(1.+(2./3.)*dot(t,t));
}
// The unnormalized form also works at the limiting grazing ray.
// Pass the components along the optical axis and sensor X and the
// squared length of the vector. The denominator is a scaled norm.
float horizontalScan(float x,float z,float rr) {
    return x*inversesqrt(max(1.e-12,(2.*rr+z*z)/3.));
}
#endif
