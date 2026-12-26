#include "png.hpp"
#include <png.h>
#include <stdexcept>
#include <string>

namespace fly {
void savePng(const char *path, VkExtent2D size, const Buffer &rgba) {
    if (!rgba.ptr || rgba.size < 4ull * size.width * size.height) {
        throw std::runtime_error("Invalid capture target");
    }
    png_image file{};
    file.version = PNG_IMAGE_VERSION;
    file.width = size.width;
    file.height = size.height;
    file.format = PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&file, path, 0, rgba.ptr, 0, nullptr)) {
        std::string reason = file.message;
        png_image_free(&file);
        throw std::runtime_error(std::string("Saving ") + path + " failed, " + reason);
    }
    png_image_free(&file);
}
} // namespace fly
