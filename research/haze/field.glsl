// The compact field spans the loaded terrain in XY. Gas samples use
// absolute height in km, with a quadratic coordinate near the surface.
const float fieldHeight=8.;
vec3 fieldSource(sampler3D medium,sampler2D distant,vec2 cell,float h,float muSun) {
    vec2 uv=gridUv(grid,cell);
    if(any(lessThan(uv,vec2(0)))||any(greaterThan(uv,vec2(1)))||h>=fieldHeight)
        return indirect(distant,h,muSun);
    float layers=textureSize(medium,0).z;
    float w=(.5+(layers-1.)*sqrt(h/fieldHeight))/layers;
    return textureLod(medium,vec3(uv,w),0.).rgb;
}
