#pragma once
// Local-only Korean BFN recognition and bitmap font selection. The game font
// supplies its own glyph order and texture hashes at runtime; no game glyphs
// are embedded in the port. Unknown BFN versions keep their original font.
#include "../../../include/helpers/bfn_blocks.h"
#include "kr_menu_glyphs.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dusk::native::krmenu {
constexpr unsigned originalPageBytes=288, metadataBytes=0x3e60;
constexpr unsigned originalGlyphs=2701;
constexpr std::uint64_t knownMetadata=0x5a6eb2178c43a598ull;
inline std::uint64_t hash(const void* bytes,std::size_t n) {
    const auto* p=static_cast<const std::uint8_t*>(bytes);
    std::uint64_t h=0xcbf29ce484222325ull;
    for(std::size_t i=0;i<n;++i) h=(h^p[i])*0x100000001b3ull;
    return h;
}
inline unsigned hangulSlot(unsigned index) {
    return index+(index<1404?300:351);
}
inline unsigned read16(const std::uint8_t* p) { return (unsigned(p[0])<<8)|p[1]; }
struct Entry {std::uint64_t hash;std::uint16_t id;};
struct Registry {
    std::array<Entry,glyphCount> entries{};
    unsigned count{};
    std::array<std::uint16_t,2429> hangulCodes{};
    unsigned hangulCodeCount{};
    bool registerBfn(const void* bytes,std::size_t extent) {
        if (!bytes || extent < metadataBytes+originalGlyphs*originalPageBytes) return false;
        const auto* b=static_cast<const std::uint8_t*>(bytes);
        if (bfn::blockCount(bytes,extent)!=9 || hash(bytes,metadataBytes)!=knownMetadata) return false;
        // Both supported Korean BFN resources share the exact table and bitmap
        // order. Read actual local page hashes; never infer from Shift-JIS text.
        if (count) return true;
        const auto* pixels=b+metadataBytes;
        auto add=[&](unsigned original,unsigned id) {
            if(original>=originalGlyphs || count>=entries.size()) return;
            entries[count++]={hash(pixels+original*originalPageBytes,originalPageBytes),std::uint16_t(id)};
        };
        for(unsigned id=0;id<hangulCount;++id) add(hangulSlot(id),id);
        // Explicit ASCII MAP2 from the recognized BFN, not guessed offsets.
        // Space is left untouched (a blank original page can be aliased).
        for(unsigned c=0x21;c<=0x7e;++c) add(read16(b+0x1740+16+(c-0x20)*2),hangulCount+c-0x20);
        std::sort(entries.begin(),entries.begin()+count,[](const Entry& a,const Entry& b){return a.hash<b.hash;});
        // The recognized MAP3 gives exact two-byte game codes for Hangul.
        const unsigned pairs=read16(b+0x1820+14);
        for(unsigned i=0;i<pairs&&i<hangulCodes.size();++i) {
            const auto* p=b+0x1820+16+i*4;
            const unsigned g=read16(p+2);
            if((g>=300&&g<=1703)||(g>=1755&&g<=2700))hangulCodes[hangulCodeCount++]=std::uint16_t(read16(p));
        }
        std::sort(hangulCodes.begin(),hangulCodes.begin()+hangulCodeCount);
        return true;
    }
    bool isHangulCode(unsigned code) const {
        return code<=0xffff&&std::binary_search(hangulCodes.begin(),hangulCodes.begin()+hangulCodeCount,std::uint16_t(code));
    }
    int find(const void* page) const {
        if (!page || !count) return -1;
        const auto h=hash(page,originalPageBytes);
        auto it=std::lower_bound(entries.begin(),entries.begin()+count,h,
                                 [](const Entry& a,std::uint64_t b){return a.hash<b;});
        if(it==entries.begin()+count || it->hash!=h) return -1;
        const auto id=it->id;
        // A duplicate shape may represent a different code. Fall back rather
        // than changing the character in that case.
        for(++it;it!=entries.begin()+count&&it->hash==h;++it) if(it->id!=id)return -1;
        return id;
    }
};
inline Registry registry;
inline unsigned i4Offset(unsigned width,unsigned x,unsigned y) {
    return ((y/8)*(width/8)+x/8)*32+(y%8)*4+(x%8)/2;
}
// 8-pixel Galmuri7 for dense text; 12-pixel Galmuri11 otherwise.
// 12 pixels use a padded 16x16 texture, with UV cropping in J2DNative.
inline void makePage(unsigned id,unsigned side,std::uint8_t* out) {
    const unsigned width=side==8?8:16;
    std::memset(out,0,width*width/2);
    if(id>=glyphCount)return;
    auto sample=[&](unsigned x,unsigned y) {
        if(x>=side||y>=side)return 0u;
        const unsigned row=side==8?rows8[id][y]:rows12[id][y];
        return ((row>>(side-1-x))&1)?15u:0u;
    };
    for(unsigned y=0;y<width;++y)for(unsigned x=0;x<width;x+=2)
        out[i4Offset(width,x,y)]=std::uint8_t((sample(x,y)<<4)|sample(x+1,y));
}
} // namespace dusk::native::krmenu
