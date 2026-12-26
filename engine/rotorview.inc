#ifndef FLY_ROTORVIEW_LAYOUT
#define FLY_ROTORVIEW_LAYOUT
// Shared CPU and GPU layout for cylindrical sections and the projected
// normal atlas. Fourteen tiles per row let a single linear sampler serve
// both parts of the table.
const int rotorColumns = 448;
const int rotorLevels = 49;
const int rotorTiles = 14;
const int rotorFaceWidth = rotorColumns / rotorTiles;
const int rotorFaceHeight = 24;
const int rotorSlopes = (rotorLevels + 1) / 2;
const int rotorFaceStart = 3 * rotorLevels + 1;
const int rotorRows = rotorFaceStart + ((rotorSlopes + rotorTiles - 1) / rotorTiles) * rotorFaceHeight;

// Shaft stations and conservative bounds for identifying moving blockers
// in the common aircraft shadow map. Units are metres.
#ifdef __cplusplus
#define FLY_ROTOR_FLOAT constexpr float
#else
#define FLY_ROTOR_FLOAT const float
#endif
FLY_ROTOR_FLOAT rotorFront = 5.19f;
FLY_ROTOR_FLOAT rotorRear = 4.715f;
FLY_ROTOR_FLOAT rotorAxialBound = .126f;
FLY_ROTOR_FLOAT rotorVolumeRadius = 2.04f;
FLY_ROTOR_FLOAT rotorRootRadius = .415f;
FLY_ROTOR_FLOAT rotorTipPaint = 1.884f;
#undef FLY_ROTOR_FLOAT
#endif
