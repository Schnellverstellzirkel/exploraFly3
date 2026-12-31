struct Packet {
    uint count, instances, first, base, start;
};
struct Triangle { vec4 a,b,c; };
const uint maxStrips=262144u;
layout(std430,binding=STRIPS) STRIPS_ACCESS buffer Stream {
    Packet command[7];
    uint allocated;
    uint address[6*maxStrips];
    Triangle strips[];
};
