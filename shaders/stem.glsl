#ifndef EXPLORA_STEM
#define EXPLORA_STEM
// Same 1/512 m bin centres and spare bits as PackedCrown.
uint stemXY(uint site){return site&~3u;}
uint stemKind(uint site){return site&3u;}
uint stemSeed(uint xy){
    uint z=xy*0x7feb352du;
    z^=z>>16;
    z*=0x846ca68bu;
    return z^(z>>16);
}
float stemRadius(float extent,uint seed){
    return extent*(.052-.0032*float((seed>>12)&3u));
}
#endif
