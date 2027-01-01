#pragma once

#include <cstddef>
#include <cstdint>

// Nintendo BFN font blocks are big-endian. Some patched fonts keep the
// original block count even though they replace several blocks with one.
// The declared file extent and validated block chain, not that stale count,
// are the authority. Never walk beyond the supplied resource.
namespace dusk::bfn {
inline std::uint32_t be32(const unsigned char* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | p[3];
}
inline std::uint32_t blockCount(const void* bytes, std::size_t extent) {
    if (!bytes || extent < 32) return 0;
    const auto* p = static_cast<const unsigned char*>(bytes);
    if (be32(p) != 0x464f4e54 || be32(p + 4) != 0x62666e31) return 0;
    const std::size_t end = be32(p + 8);
    if (end < 32 || end > extent) return 0;
    std::size_t at = 32;
    std::uint32_t count = 0;
    while (at < end) {
        if (end - at < 8) return 0;
        const auto tag = be32(p + at);
        const auto size = be32(p + at + 4);
        // The consuming parsers read these fixed headers.
        std::uint32_t minSize = 8;
        switch (tag) {
        case 0x494e4631: minSize = 32; break; // INF1
        case 0x57494431: minSize = 12; break; // WID1
        case 0x474c5931: minSize = 32; break; // GLY1
        case 0x4d415031: minSize = 16; break; // MAP1
        }
        if (size < minSize || size > end - at || (size & 3)) return 0;
        at += size;
        if (++count > 65535) return 0;
    }
    return count;
}
} // namespace dusk::bfn
