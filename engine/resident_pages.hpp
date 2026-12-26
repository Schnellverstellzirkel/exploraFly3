#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#if defined(__linux__) && defined(__x86_64__)
#include <sys/mman.h>
#endif

namespace fly::resident {
// Dense, fully written survey grids. Hint only complete 2 MiB subranges
// of this allocation before the first write. Kernel policy decides whether
// a large page is available. The grid works equally with ordinary pages.
template <class T> std::vector<T> zeroGrid(size_t count) {
    std::vector<T> grid;
#if defined(MADV_HUGEPAGE) && defined(__linux__) && defined(__x86_64__)
    grid.reserve(count);
    constexpr uintptr_t mask = (1u << 21) - 1;
    auto ptr = reinterpret_cast<uintptr_t>(grid.data());
    auto first = (ptr + mask) & ~mask, last = (ptr + count * sizeof(T)) & ~mask;
    if (ptr && last > first) {
        (void)madvise(reinterpret_cast<void *>(first), last - first, MADV_HUGEPAGE);
    }
#endif
    grid.resize(count);
    return grid;
}
} // namespace fly::resident
