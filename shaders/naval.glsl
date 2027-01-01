// Square-ended naval codes use filled outlines. The twelve tiles are
// packed into unused punctuation slots in the shared lettering sheet.
// Codes 35/36 = 2/7, 38 = R, 59–64 = O/Y/A/L/N/V, 91–93 = Z/4/9.
const uvec3 code272=uvec3(0x20232423u,0x20202020u,0x20202020u);
const uvec3 royalNavy=uvec3(0x3d3c3b26u,0x3d3f203eu,0x20203c40u);
const uvec3 vz749=uvec3(0x5c245b40u,0x2020205du,0x20202020u);
const float codeMean=.34858,navyMean=.30297,serialMean=.32291;

float paintGlyph(uvec3 text,int count,int i,vec2 p,float lod,float w){
    if(i<0||i>=count||abs(p.x)>=7.4)return 0.;
    uint glyph=((text[i/4]>>(8*(i%4)))&255u)-32u;
    if(glyph==0u)return 0.;
    vec2 uv=(vec2(glyph&7u,glyph>>3u)+.5+p/16.)*.125;
    vec2 ink=textureLod(lettering,uv,lod).rg;
    float edge=clamp(.5+(1.-ink.x*2.)/max(.011,w),0.,1.);
    return mix(edge,ink.y,smoothstep(.30,.64,w));
}
float paintSample(uvec3 text,int count,vec2 q,float pitch,float lod,float w){
    if(abs(q.y)>=7.4)return 0.;
    float cell=q.x/pitch+.5*float(count);
    int i=int(floor(cell));
    vec2 p=vec2((fract(cell)-.5)*pitch,q.y);
    float ink=paintGlyph(text,count,i,p,lod,w);
    // At small sizes a filtered edge crosses a tile boundary. Recover
    // the neighbouring outline from its own padded tile.
    if(abs(p.x)+min(3.,1.27*w)>pitch-3.34){
        int next=p.x<0.?-1:1;
        p.x-=float(next)*pitch;
        ink+=paintGlyph(text,count,i+next,p,lod,w);
    }
    return min(1.,ink);
}

// The pixel maps to a parallelogram with covariance J J^T / 12.
// A mip box reconstructed with a tent filter has variance s² / 4.
// Match the minor axis with that variance, then distribute probes
// along the principal axis to carry the remaining second moment.
float navalFilter(uvec3 text,int count,vec2 q,float pitch,float inkMean,vec2 du,vec2 dv){
    vec2 halfExtent=vec2(.5*pitch*float(count),5.);
    vec2 footprint=abs(du)+abs(dv);
    if(any(greaterThan(abs(q),halfExtent+footprint*.5+.2)))return 0.;
    vec2 diag=du*du+dv*dv;
    vec2 eig=vec2(diag.x-diag.y,2.*(du.x*du.y+dv.x*dv.y));
    float diff=length(eig),tr=diag.x+diag.y;
    float major2=.5*(tr+diff);
    float short2=max(.0625*major2,.5*(tr-diff));
    float w=sqrt(short2);
    // Linear interpolation of area samples mixes variances, so choose
    // the trilinear weight in variance instead of logarithmic space.
    float variance=max(1.,short2*(16./3.));
    float level=floor(.5*log2(variance));
    float lod=level+(variance*exp2(-2.*level)-1.)/3.;
    float ink;
    if(diff<.004||major2<1.24*short2){
        ink=paintSample(text,count,q,pitch,lod,w);
    }else{
        vec2 axis=eig.x>=0.?vec2(diff+eig.x,eig.y):vec2(eig.y,diff-eig.x);
        bool four=major2>4.*short2;
        vec2 stepSize=axis*sqrt((major2-short2)/((four?60.:12.)*dot(axis,axis)));
        ink=.5*(paintSample(text,count,q-stepSize,pitch,lod,w)
               +paintSample(text,count,q+stepSize,pitch,lod,w));
        if(four)ink=.5*ink+.25*(paintSample(text,count,q-3.*stepSize,pitch,lod,w)
                         +paintSample(text,count,q+3.*stepSize,pitch,lod,w));
    }
    vec2 width=max(footprint,vec2(1e-5));
    vec2 fill=clamp((halfExtent+.5*width-abs(q))/width,vec2(0.),min(vec2(1.),2.*halfExtent/width));
    return mix(ink,inkMean*fill.x*fill.y,smoothstep(16.,64.,short2));
}

#ifndef NAVAL_PROBE
float navalCode(uvec3 text,int count,vec2 p,float height,float pitch,float inkMean,mat2 dp){
    float k=10./height;
    return navalFilter(text,count,p*k,pitch,inkMean,dp[0]*k,dp[1]*k);
}
#endif
