#include "crowns-format.hpp"
#include "lanes.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace fly {
namespace {
// Groups of measured crowns at 1/16 m offsets from a 10 m cell corner.
// Each of four altitude bands and 16 fractional covers has 64 groups.
struct Record {
    uint8_t x, y, height, radius;
};

struct Library {
    static constexpr unsigned groups = 4 * 16 * 64;
    static constexpr unsigned limit = 17;
    std::array<uint16_t, groups + 1> begin;
    struct Input {
        std::array<uint16_t, groups + 1> offsets;
        std::array<Record, UINT16_MAX> samples;
    };

    struct Border { uint32_t east{}, north{}; };
    std::vector<Record> oriented;
    unsigned stride;
    std::array<std::array<Border,groups>,8> masks;

    Library() {
        static_assert(offsetof(Input, samples) == sizeof begin && sizeof(Record) == 4);
        auto close = [](FILE *f) { std::fclose(f); };
        std::unique_ptr<FILE, decltype(close)> file(std::fopen("assets/stands.efp", "rb"), close);
        auto data = std::make_unique_for_overwrite<Input>();
        auto &samples = data->samples;
        crown_file::Header h;
        if (!file || std::fread(&h, sizeof h, 1, file.get()) != 1 || h.magic != 0x31504645 ||
            !h.count || h.count > samples.size()) {
            throw std::runtime_error("Missing or invalid forest templates assets/stands.efp");
        }
        size_t bytes = sizeof begin + sizeof(Record) * h.count;
        if (std::fread(data.get(), 1, bytes, file.get()) != bytes || std::fgetc(file.get()) != EOF ||
            crown_file::crc32c(std::as_bytes(std::span{data.get(), 1}).first(bytes)) != h.checksum) {
            throw std::runtime_error("Corrupt forest templates");
        }
        begin = data->offsets;
        if (
            begin[0] || begin[groups] != h.count) {
            throw std::runtime_error("Corrupt forest templates");
        }
        for (unsigned i = 0; i < groups; ++i) {
            if (unsigned(begin[i + 1] - begin[i]) > limit) {
                throw std::runtime_error("Bad forest template index");
            }
        }
        for (unsigned i = 0; i < h.count; ++i) {
            auto c = samples[i];
            if (c.x >= 160 || c.y >= 160 || c.height < 21 || c.height > 240 || !c.radius) {
                throw std::runtime_error("Bad forest template row");
            }
        }

        // The earlier cell wins an edge conflict. Match the measured marginal
        // density by contracting the receiving edge in the proposal distribution.
        auto permit = [](int v) {
            float x=v+.5f;
            float correction = x<24 ? x*.225f*(1.f-x/48.f) : (160.f-x)*2.7f/136.f;
            return uint8_t(x-correction);
        };
        stride = h.count;
        oriented.resize(8*stride);
        for(unsigned t=0;t<8;++t) {
            for(unsigned k=0;k<groups;++k) {
                for(unsigned i=begin[k];i<begin[k+1];++i) {
                    auto c=samples[i];
                    if (t&1) std::swap(c.x,c.y);
                    c.x=permit(t&2?159-c.x:c.x);
                    c.y=permit(t&4?159-c.y:c.y);
                    oriented[t*stride + i]=c;
                    if(c.x>=136) masks[t][k].east|=1u<<(i-begin[k]);
                    if(c.y>=136) masks[t][k].north|=1u<<(i-begin[k]);
                }
            }
        }
    }
};

inline uint32_t mix(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    return v ^ (v >> 16);
}

struct Cell {
    const Record *samples;
    Library::Border mask;

    bool near(int x, int y, uint32_t bits) const {
        while(bits) {
            const auto &p=samples[std::countr_zero(bits)];
            int dx=x-p.x, dy=y-p.y;
            if(dx*dx+dy*dy<24*24) return true;
            bits&=bits-1;
        }
        return false;
    }
    bool west(int s,int t) const {return near(s+160,t,mask.east);}
    bool south(int s,int t) const {return near(s,t+160,mask.north);}
};

// A 32-bit hash supplies four approximately independent bytes. Interpolate
// their centred sum on a 40 m grid. Normalize the changing variance before
// mapping it through a smooth approximation to the normal CDF.
struct Stand {
    int samples[6][6];
    int i, j;
    void prepare(int x,int y,unsigned island){
        i=x>>2;
        j=y>>2;
        unsigned origin=i+j*2048+island*(1u<<22);
        for(int b=0;b<6;++b){
            for(int a=0;a<6;++a){
                uint32_t v=mix((origin+a+b*2048)^0xd541638bu);
                samples[b][a]=int((v&255)+((v>>8)&255)+((v>>16)&255)+(v>>24))-510;
            }
        }
    }
    unsigned rank(int x, int y, uint32_t random,float residual) const {
        int u=x&3,v=y&3;
        int a=(x>>2)-i,b=(y>>2)-j;
        auto row=[&](int k){ return (4-u)*samples[k][a]+u*samples[k][a+1]; };
        int z = (4-v)*row(b)+v*row(b+1)+(int(random>>24)-128)*4;
        constexpr float scale[] = {.25f,.31622777f,.35355339f,.31622777f};
        float t=std::clamp(.5f+float(z)*scale[u]*scale[v]*(.230f/147.8f)+residual*.022f,0.f,1.f);
        return unsigned(t*t*(3-2*t)*63.999f);
    }
};
} // namespace

std::size_t fillCrowns(std::span<Crown> out, const Terrain &field, const Survey &survey, Region region,
                       uint32_t page, std::span<const uint32_t> laneWords, std::span<const Crown> observed) {
    const unsigned island = unsigned(region);
    if (island >= survey.cells.size() || page >= 320 * 320 ||
        survey.cells[island].size() != gridArea) {
        return 0;
    }
    const auto *cells = survey.cells[island].data();
    const uint16_t *base = nullptr;
    for (int j = 0; j < field.height / gridSide && !base; ++j) {
        for (int i = 0; i < field.width / gridSide; ++i) {
            if (field.regions.at(i, j) == region) {
                base = field.values.data() + gridSide * (i + j * field.width);
                break;
            }
        }
    }
    if (!base) return 0;
    if (out.size() < crownCapacity) throw std::length_error("Need crownCapacity records");
    const int px = int(page % 320) * 128, py = int(page / 320) * 128;
    constexpr int west = 20480 + 2800, south = 20480 + 1000;
    const bool surveyed = region == Region::olden && !observed.empty() && px + 128 > west &&
                          py + 128 > south && px < west + 4096 && py < south + 4096;
    size_t count = 0;
    if (surveyed) {
        auto rows = crownPage(observed, page - 160 * 321);
        if (rows.size() > out.size()) throw std::length_error("Crowded measured page");
        for (auto c : rows) {
            c.x = uint16_t(c.x + (west - px) * 16);
            c.y = uint16_t(c.y + (south - py) * 16);
            out[count++] = c;
        }
        if (px >= west + 2 && px + 128 <= west + 4094 && py >= south + 2 && py + 128 <= south + 4094) return count;
    }
    static const Library lib;
    const bool roads = laneWords.size() >= lanes::roots &&
                       (laneWords[island * 320 * 320 + page] >> 16);
    const int x0 = (px - 2) / 10, y0 = (py - 2) / 10;
    const int x1 = std::min(gridSide - 2, (px + 129) / 10);
    const int y1 = std::min(gridSide - 2, (py + 127) / 10);
    // Compare each placement against earlier unfiltered neighbours. Only
    // one row of history is needed, independent of page generation order.
    Cell rows[2][18]{};
    Stand stand;
    bool initialized=false;
    for (int y = y0; y <= y1; ++y) {
        Cell *row = rows[y & 1] + 1;
        Cell *previous = rows[1 - (y & 1)] + 1;
        for (int x = x0; x <= x1; ++x) {
            const int j = x - x0;
            Cell &tile = row[j];
            tile.mask={};
            uint16_t texel = cells[x + y * gridSide];
            unsigned cover = texel >> 12;
            if (!cover || ((texel >> 4) & 15) < 7) continue;
            const auto *p = base + x + y * field.width;
            int a = p[0], b = p[1], c = p[field.width], d = p[field.width + 1];
            int h = a + b + c + d - 4 * 2048;
            int dx = b + d - a - c, dy = c + d - a - b;
            if (h <= 0 || h >= 1000 * 64 || float(dx) * dx + float(dy) * dy > 560.f * 560.f) continue;
            uint32_t id = (x + y * gridSide) + island * gridArea;
            uint32_t random = mix(id ^ 0xbb67ae85u);
            // Share a stand's maturity in nearby cells without hard square edges.
            if(!initialized){
                stand.prepare(x0,y0,island);
                initialized=true;
            }
            // Dense neighbours predict taller stands even at fixed local
            // cover. Recenter the four-sample mean on the training data.
            float residual=0;
            if(x>=2 && y>=2 && x<gridSide-2 && y<gridSide-2){
                constexpr float expected[]{0,2.0f,3.2f,4.2f,4.8f,5.4f,6.2f,7.f,7.8f,
                                           8.6f,9.5f,10.4f,11.2f,12.1f,12.8f,13.4f};
                const auto* q=cells+x+y*gridSide;
                int total=(q[-2]>>12)+(q[2]>>12)+(q[-2*gridSide]>>12)+(q[2*gridSide]>>12);
                residual=.25f*total-expected[cover];
            }
            unsigned rank=stand.rank(x,y,random,residual);
            unsigned band = (h > 300 * 64) + (h > 600 * 64) + (h > 800 * 64);
            unsigned k = (band * 16 + cover) * 64 + rank;
            int ox = (x * 10 - px) * 16, oy = (y * 10 - py) * 16;
            bool wet = std::min({a, b, c, d}) <= 2048;
            unsigned sym=(random>>4)&7;
            tile.samples=lib.oriented.data()+sym*lib.stride+lib.begin[k];
            tile.mask=lib.masks[sym][k];
            int n=lib.begin[k+1]-lib.begin[k];
            if (!n || ox<=-160 || oy<=-160 || ox>=2048) continue;
            if (count+unsigned(n)>out.size()) throw std::length_error("Crowded mixed page");
            for (int i=0;i<n;++i) {
                auto tree=tile.samples[i];
                int s=tree.x,t=tree.y;
                int xx=ox+s,yy=oy+t;
                if (unsigned(xx) >= 2048 || unsigned(yy) >= 2048) continue;
                if (surveyed && unsigned(xx + (px - west) * 16 - 24) < 65536 - 48 &&
                    unsigned(yy + (py - south) * 16 - 24) < 65536 - 48) continue;
                if (s < 24 && row[j-1].west(s,t)) continue;
                if (t < 24 && (previous[j].south(s,t) ||
                    (s < 24 && previous[j-1].south(s+160,t)) ||
                    (s >= 136 && previous[j+1].south(s-160,t)))) continue;
                if (wet) {
                    float f = (s + .5f) / 160, g = (t + .5f) / 160;
                    if ((a + (b-a)*f)*(1-g) + (c+(d-c)*f)*g <= 2048) continue;
                }
                if (roads && lanes::clearance(laneWords, int(island), px + (xx + .5) / 16,
                                     py + (yy + .5) / 16) < .35) continue;
                out[count++] = {uint16_t(xx), uint16_t(yy), tree.height, tree.radius};
            }
        }
    }
    return count;
}
} // namespace fly
