layout(binding=22) uniform sampler2D waterField;
layout(binding=24) uniform sampler2D waterOptics;
const float waterRows=144.;

struct WaterSite { float metres, slope, wind, reach; };

WaterSite basinAt(vec2 cell) {
    vec2 uv=gridUv(grid,cell);
    vec4 r=textureLod(waterField,uv,0.);
    // The survey edge is already deep ocean. Let upwind terrain continue
    // to shelter water beyond it over the reach of the wind model.
    vec2 gap=max(max(-uv,uv-1.),0.);
    if(any(greaterThan(gap,vec2(0)))) {
        float t=smoothstep(0.,1770.,length(gap/grid.anchor.zw)*grid.eye.w);
        r=mix(r,vec4(1.,sqrt(.35),1.,1.),t);
    }
    return WaterSite(576.*r.x*r.x-64.,r.y*r.y,r.z,r.w);
}

float depthAt(WaterSite site) {
    return max(0.,site.metres*site.slope);
}
