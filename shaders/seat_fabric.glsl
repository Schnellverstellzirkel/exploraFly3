// The seat charts are metric. Fabric tags share the integrated Charlie
// lobe with the existing cockpit webbing.
bool seatCloth(int id) { return id>=40&&id<=46; }
bool seatChart(int id) {
    return (material==LEATHER&&id>=40&&id<=48)||(material==SEAT_FRAME&&id==49);
}
void seatFinish(int id,inout vec3 base,inout float rough,inout float metal,
                inout vec3 n,inout float ao,vec2 dx,vec2 dy,vec3 rx,vec3 ry) {
    if(id==49)base=vec3(.033,.039,.037);
    else if(id>=47)base=vec3(.016,.013,.011);
    else base=(id==41||id==43||id==46)?vec3(.379,.312,.194):vec3(.098,.099,.063);
}
