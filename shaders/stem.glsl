#ifndef EXPLORA_STEM
#define EXPLORA_STEM
uint stemSeed(uint xy){
    uint z=xy*0x7feb352du;
    z^=z>>16;
    z*=0x846ca68bu;
    return z^(z>>16);
}
uint stemKind(uint seed,uint code){
    uint height=(code>>16)&255u,extent=code>>24;
    return (seed&255u)<(extent>height*2u?170u:65u)?2u:((seed>>10)&1u);
}
float stemRadius(float extent,uint seed){
    return extent*(.052-.0032*float((seed>>12)&3u));
}
#endif
