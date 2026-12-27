layout(std430,binding=2) readonly buffer Library {uvec4 vertices[];};
// Shared by eye and directional casting paths. In particular the
// growth direction, basal attachment and tip deflection are identical.
vec3 plantPoint(out uvec4 item,out vec4 lighting,out mat3 pose){
    uint kind=uint(gl_VertexIndex)>>16;
    Batch range=batches[kind];
    Colony plant=colonies[colonyRow(range,gl_InstanceIndex)];
    uint address=range.firstVertex+range.step*plant.attributes.w+(uint(gl_VertexIndex)&65535u);
    item=vertices[address];
    vec3 p=vec3(unpackSnorm2x16(item.x),unpackSnorm2x16(item.y).x);
    float h=max(0.,p.z+.2*length(p.xy));
    vec4 flex=unpackSnorm4x8(plant.attributes.y);
    lighting=unpackUnorm4x8(plant.attributes.z);
    pose=growthFrame(kind,unpackSnorm2x16(plant.attributes.x),flex.xy);
    p=pose*p;
    p.xy+=flex.zw*(min(.11,.47*h)*h);
    return plant.root.xyz+p*plant.root.w;
}
