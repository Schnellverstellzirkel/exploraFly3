#pragma once
#include "regional-grid.hpp"
#include <memory>
#include <tiffio.h>
#include <type_traits>

namespace regional {
// Read the requested window only. Windows and map transforms come from the
// checksum-pinned surveys in tools/regions. Some are sparse local COG copies.
template <typename Pixel>
Survey readSurvey(const char *file, int width, int height, int left, int top, int w, int h) {
    std::unique_ptr<TIFF, decltype(&TIFFClose)> handle(TIFFOpen(file, "r"), TIFFClose);
    auto t = handle.get();
    uint32_t cols{}, rows{}, tw{}, th{};
    uint16_t bits{}, fmt{}, channels{};
    if (!t) {
        throw std::runtime_error("Can't open regional survey");
    }
    TIFFGetField(t, TIFFTAG_IMAGEWIDTH, &cols);
    TIFFGetField(t, TIFFTAG_IMAGELENGTH, &rows);
    TIFFGetField(t, TIFFTAG_TILEWIDTH, &tw);
    TIFFGetField(t, TIFFTAG_TILELENGTH, &th);
    TIFFGetField(t, TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetFieldDefaulted(t, TIFFTAG_SAMPLESPERPIXEL, &channels);
    TIFFGetFieldDefaulted(t, TIFFTAG_SAMPLEFORMAT, &fmt);
    auto expected = std::is_floating_point_v<Pixel> ? SAMPLEFORMAT_IEEEFP
                    : std::is_signed_v<Pixel>       ? SAMPLEFORMAT_INT
                                                    : SAMPLEFORMAT_UINT;
    if (cols != uint32_t(width) || rows != uint32_t(height) || !tw || !th || tw > 4096 ||
        th > 4096 || bits != sizeof(Pixel) * 8 || fmt != expected || channels != 1 || left < 0 ||
        top < 0 || w < 1 || h < 1 || left + w > width || top + h > height) {
        throw std::runtime_error("Unexpected regional survey format");
    }
    std::vector<Pixel> buf(tw * th);
    Survey out(w, h);
    for (int y = top / int(th) * int(th); y < top + h; y += int(th)) {
        for (int x = left / int(tw) * int(tw); x < left + w; x += int(tw)) {
            if (TIFFReadTile(t, buf.data(), x, y, 0, 0) != tmsize_t(tw * th * sizeof(Pixel))) {
                throw std::runtime_error("Missing or short regional survey tile");
            }
            int begin = std::max(left, x), end = std::min(left + w, x + int(tw));
            for (int j = std::max(y, top); j < std::min(top + h, y + int(th)); j++) {
                std::copy_n(buf.data() + (j - y) * tw + begin - x, end - begin,
                            out.z.data() + size_t(j - top) * w + begin - left);
            }
        }
    }
    return out;
}
} // namespace regional
