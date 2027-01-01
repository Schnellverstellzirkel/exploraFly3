// A 32 m stand in horizontal coordinates. The same horizontal footprint
// extends farther uphill on the surface, and shoots grow toward light.
// The soft site mask retires the chart before it becomes singular.
vec4 heathField(vec2 point,float radius) {
    float level=max(1.,log2(max(.01,16.*radius))+.085);
    float layer=textureSize(grassScan,0).z>=5?4.:2.;
    vec4 field=textureLod(grassScan,vec3(point*(1./32.),layer),level);
    return vec4((field.rg*255.-128.)*(1./127.),field.b,field.a*(255./182.));
}
