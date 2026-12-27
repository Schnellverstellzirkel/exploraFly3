// A 32-bit reference identifies a virtual tile and its physical slot.
// Clip in texel units to keep adjacent physical tiles independent.
out float gl_ClipDistance[4];
vec4 tilePosition(uint address, vec3 point){
    vec2 leaf=vec2(address&1023u,(address>>10)&1023u);
    uint index=address>>20;
    vec2 page=vec2(index%uint(tile.x),index/uint(tile.x));
    page.y-=origin.w;
    float size=tile.z+2.*tile.w;
    vec2 uv=vec2(dot(pageU,vec4(point,1.)),dot(pageV,vec4(point,1.)));
    vec2 d=(uv-leaf)*tile.z+tile.w;
    gl_ClipDistance[0]=d.x;
    gl_ClipDistance[1]=d.y;
    gl_ClipDistance[2]=size-d.x;
    gl_ClipDistance[3]=size-d.y;
    vec2 p=(page+d/size)/tile.xy;
    return vec4(2.*p-1.,.375+point.z/solarRange,1.);
}
