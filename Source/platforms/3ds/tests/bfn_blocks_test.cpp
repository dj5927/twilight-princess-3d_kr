#include "../../../include/helpers/bfn_blocks.h"
#include <cassert>
#include <vector>

static void put(std::vector<unsigned char>& b, std::size_t at, unsigned value) {
    for (int i = 3; i >= 0; --i) { b[at+i] = value & 255; value >>= 8; }
}
int main() {
    // Synthetic patched font: stale count says 16, actual chain has nine.
    std::vector<unsigned char> b(32 + 9*32);
    put(b, 0, 0x464f4e54); put(b, 4, 0x62666e31);
    put(b, 8, unsigned(b.size())); put(b, 12, 16);
    for (unsigned i=0; i<9; ++i) {
        put(b, 32+i*32, i==0 ? 0x494e4631 : i==8 ? 0x474c5931 : 0x4d415031);
        put(b, 36+i*32, 32);
    }
    assert(dusk::bfn::blockCount(b.data(), b.size())==9);
    put(b, 12, 9); assert(dusk::bfn::blockCount(b.data(), b.size())==9);
    assert(dusk::bfn::blockCount(b.data(), b.size()-1)==0);
    put(b, 36+8*32, 0xe4000000); assert(dusk::bfn::blockCount(b.data(), b.size())==0);
    put(b, 36+8*32, 0); assert(dusk::bfn::blockCount(b.data(), b.size())==0);
}
