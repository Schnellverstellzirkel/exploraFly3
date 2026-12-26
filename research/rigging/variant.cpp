// These two workbench binaries use the production aircraft draw ranges.
// Keep the analytical slot empty with degenerate triangles so the canopy
// still starts at the same relative index and the pass cost remains visible.
#include "rigging.hpp"
namespace fly::wyvern {
#ifdef PHYSICAL_RIGGING
void physicalRigging(Builder &,bool);
void rigging(Builder &b,bool) {physicalRigging(b,false);}
#else
void rigging(Builder &,bool) {}
#endif
void riggingGlass(Builder &b) {b.indices.insert(b.indices.end(),riggingIndices,0u);}
} // namespace fly::wyvern
