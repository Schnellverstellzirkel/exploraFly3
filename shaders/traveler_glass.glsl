#ifndef TRAVELER_GLASS_GLSL
#define TRAVELER_GLASS_GLSL
#include "windshield.glsl"

// Effective plane through the side return in traveler::Mesh::bow.
// Use the same rolled edge for light reaching the sheet and the bezel.
#include "traveler_pane.inc"
const vec3 portBend=portCorner+.004*portRight+.009*portUp;

float rolledEdgeLight(Pane p,vec3 lamp) {
    return edgeScatter(p,.025,dot(portNormal,lamp));
}
#endif
