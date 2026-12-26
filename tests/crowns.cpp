#include "crowns-format.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

int main() try {
    constexpr char test[] = "123456789";
    if (fly::crown_file::portable(std::as_bytes(std::span{test, 9})) != 0xe3069283u) {
        throw std::runtime_error("CRC32C test vector failed");
    }
    auto trees = fly::readCrowns();
    for (size_t n = 1; n < 32 && n <= trees.size(); n++) {
        auto first = std::span{trees}.first(n);
        if (fly::crown_file::checksum(first) != fly::crown_file::portable(std::as_bytes(first))) {
            throw std::runtime_error("CRC32C mismatch");
        }
    }
    int last = -1, empty = 0;
    uint16_t x = 0, y = 0;
    int pages = 0, lo = 255, hi = 0;
    for (auto c : trees) {
        int page = ((c.x + 2800 * 16) >> 11) + 320 * ((c.y + 1000 * 16) >> 11);
        if (page < last || (page == last && (c.y < y || (c.y == y && c.x <= x)))) {
            throw std::runtime_error("Crown order or duplicate");
        }
        if (c.height < 21 || c.height > 240 || !c.radius) {
            throw std::runtime_error("Invalid crown envelope");
        }
        lo = std::min(lo, int(c.height));
        hi = std::max(hi, int(c.height));
        pages += last != page;
        last = page;
        x = c.x;
        y = c.y;
        empty += (c.x == 0 || c.y == 0);
    }
    if (trees.empty() || empty || lo == hi) {
        throw std::runtime_error("Incomplete crown data");
    }
    size_t index = 0;
    for (uint32_t page = 0; page < 320 * 320; ++page) {
        auto found = fly::crownPage(trees, page);
        size_t first = index;
        while (index < trees.size() && fly::crownPageId(trees[index]) == page) {
            ++index;
        }
        if (found.size() != index - first ||
            (!found.empty() && found.data() != trees.data() + first)) {
            throw std::runtime_error("Crown page query mismatch");
        }
    }
    if (index != trees.size() || !fly::crownPage({}, 0).empty() ||
        !fly::crownPage(trees, UINT32_MAX).empty()) {
        throw std::runtime_error("Crown page query bounds");
    }
    printf("%zu envelopes, %d pages, height %.2f–%.2f m\n", trees.size(), pages, lo / 6., hi / 6.);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
