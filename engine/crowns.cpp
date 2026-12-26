#include "crowns-format.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace fly {
std::vector<Crown> readCrowns() {
    auto close = [](FILE *file) { std::fclose(file); };
    std::unique_ptr<FILE, decltype(close)> f(std::fopen("assets/olden.efc", "rb"), close);
    if (!f) {
        throw std::runtime_error("Missing crown survey assets/olden.efc");
    }
    // Two reads, a header and one contiguous payload. Skip the stream's
    // intermediate allocation and let fread target the result directly.
    std::setvbuf(f.get(), nullptr, _IONBF, 0);
    long length = std::fseek(f.get(), 0, SEEK_END) == 0 ? std::ftell(f.get()) : -1;
    std::rewind(f.get());
    crown_file::Header header;
    if (length <= 0 || std::fread(&header, sizeof header, 1, f.get()) != 1 ||
        header.magic != crown_file::Header{}.magic || !header.count || header.count > 4096 * 4096 ||
        size_t(length) != sizeof header + header.count * sizeof(Crown)) {
        throw std::runtime_error("Invalid crown survey header");
    }
    std::vector<Crown> records(header.count);
    if (std::fread(records.data(), sizeof(Crown), records.size(), f.get()) != records.size() ||
        crown_file::checksum(records) != header.checksum) {
        throw std::runtime_error("Corrupt crown survey");
    }
    return records;
}

std::span<const Crown> crownPage(std::span<const Crown> all, uint32_t page) {
    return std::ranges::equal_range(all, page, {}, crownPageId);
}
} // namespace fly
