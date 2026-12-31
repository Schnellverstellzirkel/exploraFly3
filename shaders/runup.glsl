#include "basins.glsl"

// Shore wetting is a material property of the receiving slope. Consult the
// same signed distance, wind shelter, open-water reach and marine fraction as
// the adjoining water. Mean sea level alone would mark dry valleys and lakes.
float runup(vec2 cell,vec3 p,vec3 macro,float footprint,float exposure,float stone,
            inout vec3 color) {
    if(p.z>=2.8 || exposure<=0.)return 0.;
    WaterSite site=basinAt(cell);
    float contact=smoothstep(-44.,-8.,site.metres)*exposure;
    if(contact<=0.)return 0.;
    float marine=marineFraction(cell,0.);
    float face=1.-smoothstep(.55,.98,macro.z);
    float fetch=site.wind*(.24+.76*site.reach);
    float top=.39+marine*(.39+.32*face+1.24*fetch*(.58+.42*face));
    float dz=footprint*length(macro.xy);
    // Mip-filter the irregular edge of the wet zone in ground metres.
    float fold=textureLod(geologyLayers,(p.xy+vec2(.36,-.48)*p.z)/116.,
                          log2(max(.01,8.8*footprint))).a-.5;
    float rim=top*(1.+.47*fold);
    float wet=contact*(1.-smoothstep(.11,rim,p.z));
    color*=mix(vec3(1.),vec3(.50,.53,.56),wet);
    // Tar lichen and wrack are a discontinuous, marine, hard-substrate
    // feature. Widen their vertical footprint and conserve their area rather
    // than drawing a fixed stripe on every zero-plane shore.
    float band=max(.14,.28*top);
    float halfSpan=band+.52*dz;
    float d=abs(p.z-.47*rim);
    float cover=clamp((halfSpan-d)/max(.09,dz),0.,1.);
    cover=min(cover,2.*band/max(.09,dz));
    float lichen=cover*stone*marine*contact*smoothstep(-.21,.17,fold);
    color=mix(color,vec3(.013,.018,.010),.61*lichen);
    return wet;
}
