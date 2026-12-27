#ifndef SENSOR_SCAN_GLSL
#define SENSOR_SCAN_GLSL
// Rectilinear ray slopes (right, down) -> positions on the physical
// sensor, in units of focal length. Match atan(r)/r to second order.
// The radial map stays monotonic and bounded even in a very wide view.
vec2 sensorPosition(vec2 t) {
    return t*inversesqrt(1.+(2./3.)*dot(t,t));
}
#endif
