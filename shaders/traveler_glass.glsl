#ifndef TRAVELER_GLASS_GLSL
#define TRAVELER_GLASS_GLSL
#include "windshield.glsl"

// Effective plane through the side return in traveler::Mesh::bow.
// Use the same rolled edge for light reaching the sheet and the bezel.
const vec3 portNormal=vec3(-.70294,.62676,-.33623);
const vec3 portRight=vec3(.665505,.746394,0.);
const vec3 portUp=vec3(-.250960,.223762,.941780);
const vec3 portCorner=vec3(-.17851,.330,.05427);
const vec3 portBend=portCorner+.004*portRight+.009*portUp;

float rolledEdgeLight(Pane p,vec3 lamp) {
    return edgeScatter(p,.025,dot(portNormal,lamp));
}
#endif
