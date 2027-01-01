#include "regional.hpp"
#include "survey.hpp"
#include <bit>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <zstd.h>

namespace fly {
namespace {
void readAsset(const char *path, std::span<uint8_t> out) {
    auto close = [](FILE *file){ std::fclose(file); };
    std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
    if (!f || std::fseek(f.get(),0,SEEK_END)) {
        throw std::runtime_error(std::string("Missing ground material ") + path);
    }
    long size = std::ftell(f.get());
    std::rewind(f.get());
    if (size < 1 || size_t(size) > ZSTD_compressBound(out.size())) {
        throw std::runtime_error(std::string("Invalid ground material size ") + path);
    }
    std::vector<uint8_t> compressed(size);
    if (std::fread(compressed.data(), 1, size, f.get()) != compressed.size() ||
        ZSTD_decompress(out.data(), out.size(), compressed.data(),compressed.size()) != out.size()) {
        throw std::runtime_error(std::string("Corrupt ground material ") + path);
    }
}
// The sparse waterfall table carries a 16×16 clearance bitmap per wet
// 160 m page. Remove only generated canopy density. Other survey channels,
// planted records and the measured Olden swath are left intact.
void clearStreams(Survey &cover, std::span<const uint8_t> atlas) {
    constexpr unsigned size = 512, stride = 44;
    auto word = [&](unsigned i) { return unsigned(atlas[2 * i]) | unsigned(atlas[2 * i + 1]) << 8; };
    auto &tiles = cover.cells;
    for (unsigned region = 0; region < tiles.size(); ++region) {
        auto &tile = tiles[region];
        if (tile.empty()) {
            continue;
        }
        if (tile.size() != gridArea) {
            throw std::invalid_argument("Incomplete survey tile");
        }
        for (unsigned i = 0; i < 256 * 256; ++i) {
            unsigned x = i % 256, y = i / 256;
            unsigned page = word(2 * (size * y + x + region * 256) + 1);
            if (!page) {
                continue;
            }
            unsigned end = 2 * (size * 256 + stride * page);
            if (end * 2 > atlas.size()) {
                throw std::runtime_error("Invalid cascade page");
            }
            for (unsigned row = 0; row < 16; ++row) {
                unsigned occupied = word(end - 16 + row);
                while (occupied) {
                    unsigned col = std::countr_zero(occupied);
                    tile[(16 * y + row) * gridSide + 16 * x + col] &= 0xfffu;
                    occupied &= occupied - 1;
                }
            }
        }
    }
}

unsigned populated(const Terrain &field){
    unsigned used = 0;
    for (int j=0; j<field.height / gridSide; ++j) {
        for(int i=0; i<field.width / gridSide; ++i) {
            unsigned layer = unsigned(field.regions.at(i, j)) - unsigned(Region::skye);
            if(layer<regionalCount) used |= (1u<<layer);
        }
    }
    return used;
}
} // namespace

void loadGrass(const Gpu &gpu, Image &target, const Terrain *field, Survey *cover) {
    constexpr uint32_t side=512, levels=10;
    unsigned used=field?populated(*field):~0u;
    const bool dunes=used&(1u<<(unsigned(Region::dunes)-unsigned(Region::skye)));
    const bool wall=used&(1u<<(unsigned(Region::canyon)-unsigned(Region::skye)));
    // Dunes, when present, use the fixed pair of layers two and three.
    // Fjords follow with a sparse drainage table in mip zero. Independent
    // survey imports get an empty table. Keep the canyon wall last.
    bool fjords = !field;
    if (field) {
        for (int j = 0; j < field->height / gridSide; ++j) {
            for (int i = 0; i < field->width / gridSide; ++i) {
                fjords |= field->regions.at(i, j) <= Region::olden;
            }
        }
    }
    unsigned layers = 2 + unsigned(fjords) + 2 * unsigned(dunes) + unsigned(wall);
    constexpr size_t layerBytes = 4 * ((4 * side * side - 1) / 3);
    std::vector<uint8_t> data(layerBytes * layers);
    readAsset("assets/grass.mat.zst", std::span(data).first(2 * layerBytes));
    if (dunes) {
        readAsset("assets/aeolian.mat.zst", std::span(data).subspan(2 * layerBytes, 2 * layerBytes));
    }
    if (fjords) {
        size_t offset = (dunes ? 4 : 2) * layerBytes;
        auto layer = std::span(data).subspan(offset, layerBytes);
        // Stream indices are point fetched at level zero. The heath
        // samples start at level one and never interpolate with the index.
        constexpr size_t base = 4 * side * side;
        readAsset("assets/heath.mat.zst", layer.subspan(base));
        if (!field || field->surveyPath.empty()) {
            auto atlas = layer.first(base);
            readAsset("assets/cascades.zst", atlas);
            if (cover) {
                clearStreams(*cover, atlas);
            }
        }
    }
    if (wall) {
        readAsset("assets/wall.mat.zst", std::span(data).last(layerBytes));
    }
    target.create(gpu,{side,side},VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,levels,1,layers);
    Buffer stage;
    stage.create(gpu,data.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true);
    std::memcpy(stage.ptr,data.data(),data.size());
    std::array<VkBufferImageCopy,levels*6> copies{};
    VkDeviceSize offset=0;
    for(uint32_t layer=0;layer<layers;++layer) {
        for(uint32_t mip=0;mip<levels;++mip){
            auto &copy=copies[layer*levels+mip];
            auto width=side>>mip;
            copy.bufferOffset=offset;
            copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,mip,layer,1};
            copy.imageExtent={width,width,1};
            offset+=4ull*width*width;
        }
    }
    auto cmd=gpu.begin();
    target.transition(cmd,copyTo);
    vkCmdCopyBufferToImage(cmd,stage.handle,target.handle,copyTo.layout,levels*layers,copies.data());
    target.transition(cmd,sampled);
    gpu.finish(cmd);
}

void readRegionalCover(Region region, std::span<uint8_t> out) {
    constexpr std::array names{"assets/regional-skye.zst", "assets/regional-dunes.zst",
                               "assets/regional-canyon.zst", "assets/regional-tundra.zst"};
    unsigned layer = unsigned(region) - unsigned(Region::skye);
    if (layer >= names.size() || out.size() != regionalBytes) {
        throw std::runtime_error("Invalid regional cover request");
    }
    readAsset(names[layer],out);
}

void loadRegionalCover(const Gpu &gpu, Image &image, const Terrain &field) {
    unsigned used=populated(field);
    // Keep at least two layers so the default view is always a 2D array.
    // Upload only populated layers. A valid zero texel covers Norway-only views.
    const uint32_t side = used ? regionalSide : 1;
    const uint32_t layers = std::max(2u,unsigned(std::bit_width(used)));
    const size_t bytes = 2*side * side;
    const unsigned active = used ? used : 3u;
    Buffer stage;
    stage.create(gpu, std::max(size_t(4),bytes) * std::popcount(active), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    std::vector<uint8_t> decoded(bytes);
    std::array<VkBufferImageCopy,regionalCount> copies{};
    unsigned count=0;
    for(unsigned layer=0; layer<layers; ++layer) {
        if(!(active&(1u<<layer))) continue;
        if(used){
            // Decode into cacheable RAM. Zstd back references must not read
            // write-combined PCIe mappings during decompression.
            readRegionalCover(Region(unsigned(Region::skye)+layer), decoded);
        }
        auto &copy=copies[count];
        copy.bufferOffset=count*std::max(size_t(4),bytes);
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,layer,1};
        copy.imageExtent={side,side,1};
        std::memcpy(static_cast<uint8_t*>(stage.ptr)+copy.bufferOffset,decoded.data(),bytes);
        ++count;
    }
    image.create(gpu, {side,side}, VK_FORMAT_R8G8_UNORM,
                 VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,1,1,layers);
    auto cmd=gpu.begin();
    image.transition(cmd,copyTo);
    vkCmdCopyBufferToImage(cmd,stage.handle,image.handle,copyTo.layout,count,copies.data());
    image.transition(cmd,sampled);
    gpu.finish(cmd);
}
} // namespace fly
