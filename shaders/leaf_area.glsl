// 768 samples over 24 metres. A 10 m terrain anchor is always an
// integral number of texels away. Snap only the small local offset.
vec2 groundNdc(vec2 xy) {
    return (xy+grid.eye.xy-roundEven(grid.eye.xy*32.)*(1./32.))*(1./12.);
}
