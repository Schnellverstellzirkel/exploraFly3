ivec2 address(uint id){
    uint i=id-1u;
    return ivec2(i%uint(tile.x),i/uint(tile.x))*int(tile.z+2.*tile.w);
}
