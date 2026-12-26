// Vector-stroke distance when magnified, area mips for the same pen
// weights under minification. Callers supply the local pixel footprint.
layout(binding=6) uniform sampler2D lettering;
float letter(uint ascii, vec2 p, float pixel, float radius) {
    uint glyph=ascii-32u;
    vec2 cell=vec2(glyph&7u,glyph>>3u);
    vec2 uv=(cell+.5+p*(1./16.))*.125;
    float lod=log2(max(1.,pixel*4.));
    vec4 ink=textureLod(lettering,uv,lod);
    float edge=clamp(.5+(radius-ink.r*2.)/max(.014,pixel),0.,1.);
    float area=mix(ink.g,ink.b,clamp((radius-.46)/.24,0.,1.));
    area=mix(area,ink.a,clamp((radius-.70)/.24,0.,1.));
    return mix(edge,area,smoothstep(.15,1.3,lod));
}

// Up to twelve little-endian ASCII bytes, centered on the label.
float word(uvec3 text,int count,vec2 p,vec2 pixel,float height,float pen) {
    float scale=(10.+2.*pen)/height;
    float dx=max(pixel.x,pixel.y)*scale;
    vec2 q=p*scale;
    const float pitch=8.9;
    float column=q.x/pitch+.5*float(count);
    if(abs(q.y)>7.8||column<0.||column>=float(count)||dx>7.)return 0.;
    int i=int(column);
    uint glyph=(text[i/4]>>(8*(i%4)))&255u;
    return letter(glyph,vec2((fract(column)-.5)*pitch,q.y),dx,pen)*(1.-smoothstep(3.,7.,dx));
}
