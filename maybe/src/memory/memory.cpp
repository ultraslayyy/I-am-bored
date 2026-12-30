#include <memory>

#include <cstdint> // temporary

__START_USTD

void* align(std::size_t alignment, std::size_t size, void*& ptr, std::size_t& space) {
    std::size_t offset = static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(ptr) & (alignment - 1));
    if (offset != 0) {
        offset = alignment - offset; // bytes to skip
    }

    // Not enough room
    if (space < offset || space - offset < size) {
        return nullptr;
    }

    // Grow and return
    ptr = static_cast<char*>(ptr) + offset;
    space -= offset;
    return ptr;
}

__END_USTD