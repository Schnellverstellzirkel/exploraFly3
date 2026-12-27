#ifndef FLY_LAND_TILE_GLSL
#define FLY_LAND_TILE_GLSL

const uint LAND_BIN_SKY=0u;
const uint LAND_BIN_WATER=1u;
const uint LAND_BIN_TERRAIN=2u;
const uint LAND_BIN_MIXED=3u;

// The four background bins are disjoint. A pair fits in one screen of
// tile records if they grow in from opposite ends.
uint landTileIndex(uint bin,uint capacity,uint i) {
    return (bin>>1u)*capacity+((bin&1u)!=0u?capacity-1u-i:i);
}

struct LandTile {
    uint xy;
    uint occLo;
    uint occHi;
};

bool landTileOccluded(LandTile tile,uint tid) {
    uint mask=tid<32u?tile.occLo:tile.occHi;
    return ((mask>>(tid&31u))&1u)!=0u;
}

ivec2 landTilePixel(LandTile tile) {
    return ivec2(int(tile.xy&0xffffu),int(tile.xy>>16u))*8+ivec2(gl_LocalInvocationID.xy);
}

#endif
