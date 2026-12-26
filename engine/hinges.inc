// Hinge stations in metres, shared by lofting and vertex motion.
// Name, span limits, y/z at the inboard hinge pin, dy/dspan, dz/dspan.
// The rudder's span coordinate is height and its axis lies on x = 0.
HINGE(aileron, 3.820, 6.175, -.845, -.486, .245, .087)
HINGE(elevator, .235, 2.822, -6.424, .180, .0, .176)
HINGE(rudder, .760, 2.520, -6.25952, .0, .073, .0)
HINGE(brakeLower, 2.700, 3.760, -.838, -.603, .0, .096)
HINGE(brakeUpper, 2.700, 3.760, -.838, -.532, .0, .076)
#ifdef HINGE_LIMIT
HINGE_LIMIT(brakeUpperDegrees, -97.)
HINGE_LIMIT(brakeLowerDegrees, 63.)
#endif
