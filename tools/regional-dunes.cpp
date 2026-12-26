// NASADEM and Sentinel-2A. Source, transformation and credits in
// research/regions/README.md. Contains modified Copernicus Sentinel data 2026.
#include "regional-source.hpp"
#include "regional-sand.hpp"
#if __has_include(<openjpeg.h>)
#include <openjpeg.h>
#else
#include <openjpeg-2.5/openjpeg.h>
#endif
#include <memory>
#include <cstdio>

namespace regional {
Survey irradiance(const char *filename){
    auto d=std::unique_ptr<opj_codec_t,decltype(&opj_destroy_codec)>(opj_create_decompress(OPJ_CODEC_JP2),opj_destroy_codec);
    auto f=std::unique_ptr<opj_stream_t,decltype(&opj_stream_destroy)>(opj_stream_create_default_file_stream(filename,OPJ_TRUE),opj_stream_destroy);
    opj_dparameters_t param;
    opj_set_default_decoder_parameters(&param);
    opj_image_t *tile=nullptr;
    if(!d||!f||!opj_setup_decoder(d.get(),&param)||!opj_read_header(f.get(),d.get(),&tile))
        throw std::runtime_error("Can't open Sentinel survey");
    auto src=std::unique_ptr<opj_image_t,decltype(&opj_image_destroy)>(tile,opj_image_destroy);
    constexpr int start=1024,strip=5120;
    if(tile->numcomps!=1||tile->x1!=10980||tile->y1!=10980||
       !opj_set_decode_area(d.get(),tile,start,start,start+strip,start+strip)||
       !opj_decode(d.get(),f.get(),tile)||!opj_end_decompress(d.get(),f.get())||
       tile->comps[0].w!=strip||tile->comps[0].h!=strip)
        throw std::runtime_error("Invalid Sentinel survey");
    Survey out(strip,strip);
    for(size_t p=0;p<out.z.size();++p)out.z[p]=tile->comps[0].data[p]-1000;
    return out;
}
}

namespace {
using namespace regional;
constexpr Location origin{-24.720,15.360};
constexpr int window=5120,first=1024;
std::vector<float> heights(const char *path){
    constexpr int top=1650, left=400;
    auto dem=readSurvey<int16_t>(path,3601,3601,left,top,1800,1700);
    sand(dem,4.5f,6.f,80);
    Tangent map(origin);
    std::vector<float> z(fly::gridArea);
    for(int j=0;j<gridSide;++j) {
        for(int i=0;i<gridSide;++i){
            auto p=map((i-gridSide/2)*gridStep,(j-gridSide/2)*gridStep);
            z[j*gridSide+i]=float(dem.at((p.lon-15.)*3600.-left,(-24.-p.lat)*3600.-top));
        }
    }
    return z;
}
std::vector<float> band(Survey sensor,const Projection<gridSide> &transform) {
    std::vector<float> out(fly::gridArea);
    for(size_t k=0;k<out.size();++k) {
        auto p=transform[k];
        out[k]=float(sensor.at((p.e-499980)*.1-.5-first,(7300000-p.n)*.1-.5-first));
        if(out[k]<=0.) throw std::runtime_error("Missing photometric sample");
    }
    return out;
}
} // namespace

int main(int argc,char **argv)try{
    if(argc!=6)return 2;
    TIFFSetWarningHandler(nullptr);
    auto z=heights(argv[1]);
    {
        Projection<gridSide> transform(origin,33);
        auto high=band(irradiance(argv[2]),transform);
        auto low=band(irradiance(argv[3]),transform);
        auto r=band(readSurvey<uint16_t>(argv[4],10980,10980,first,first,window,window),transform);
        sandlight::fuse(z,std::move(high),std::move(low),r);
    }
    settle(z);
    writeSurface(argv[5],z);
}catch(const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
