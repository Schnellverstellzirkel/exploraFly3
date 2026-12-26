layout(binding=9) uniform sampler2D stencilAtlas;

// Four subpixel centres retain the shape of the projected pixel. For a
// half-width pixel the residual mean variance per axis is trace(J*J')/96.
// At integer mip L a box pyramid plus bilinear reconstruction adds
// (4^L - 1)/4 over level zero. Interpolate between levels in variance.
vec4 stencilFilter(vec2 q,vec2 dx,vec2 dy,vec2 centre,vec2 extent){
    float variance=(dot(dx,dx)+dot(dy,dy))*(1./96.);
    float limit=extent.y>.25?64.:32.;
    float m=min(1.+4.*variance,limit*limit);
    float lo=floor(.5*log2(m));
    float lod=lo+(m*exp2(-2.*lo)-1.)/3.;
    float fade=1.-smoothstep(limit*limit,4.*limit*limit,12.*variance);
    vec2 a=(dx+dy)*(1./2048.);
    vec2 b=(dx-dy)*(1./2048.);
    vec4 ink=textureLod(stencilAtlas,centre+clamp(q-a,-extent,extent),lod)
            +textureLod(stencilAtlas,centre+clamp(q+a,-extent,extent),lod)
            +textureLod(stencilAtlas,centre+clamp(q-b,-extent,extent),lod)
            +textureLod(stencilAtlas,centre+clamp(q+b,-extent,extent),lod);
    return ink*(.25*fade);
}
