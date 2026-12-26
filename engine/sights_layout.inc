// Body-space dimensions used by both the mesh and the local optical bounce.
// The lens slope is drise/dradius at the edge, a positive magnitude.
#ifdef __cplusplus
#define SIGHT_VALUE constexpr double
#else
#define SIGHT_VALUE const float
#endif
SIGHT_VALUE sightHalfWidth = .068;
SIGHT_VALUE sightRear = .542;
SIGHT_VALUE sightFront = .668;
SIGHT_VALUE sightLensX = .030;
SIGHT_VALUE sightLensY = .574;
SIGHT_VALUE sightLensZ = 1.4021;
SIGHT_VALUE sightLensRadius = .025;
SIGHT_VALUE sightLensSlope = .153;
#undef SIGHT_VALUE
