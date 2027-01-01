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
// The engine's standard halfwidth-to-fullwidth Shift-JIS code conversion.
// Only aliases actually pointing to the BFN's known Latin page range are used.
inline constexpr std::uint16_t fullwidthAscii[95]={
    0x8140,0x8149,0x8168,0x8194,0x8190,0x8193,0x8195,0x8166,0x8169,0x816A,0x8196,0x817B,
    0x8143,0x817C,0x8144,0x815E,0x824F,0x8250,0x8251,0x8252,0x8253,0x8254,0x8255,0x8256,
    0x8257,0x8258,0x8146,0x8147,0x8183,0x8181,0x8184,0x8148,0x8197,0x8260,0x8261,0x8262,
    0x8263,0x8264,0x8265,0x8266,0x8267,0x8268,0x8269,0x826A,0x826B,0x826C,0x826D,0x826E,
    0x826F,0x8270,0x8271,0x8272,0x8273,0x8274,0x8275,0x8276,0x8277,0x8278,0x8279,0x816D,
    0x818F,0x816E,0x814F,0x8151,0x8165,0x8281,0x8282,0x8283,0x8284,0x8285,0x8286,0x8287,
    0x8288,0x8289,0x828A,0x828B,0x828C,0x828D,0x828E,0x828F,0x8290,0x8291,0x8292,0x8293,
    0x8294,0x8295,0x8296,0x8297,0x8298,0x8299,0x829A,0x816F,0x8162,0x8170,0x8160
};
struct Entry {std::uint64_t hash;std::uint16_t id;};
struct Registry {
    std::array<Entry,glyphCount+64> entries{};
    unsigned count{};
    std::array<std::uint16_t,2429> hangulCodes{};
    unsigned hangulCodeCount{};
    std::array<bool,95> fullwidthPresent{};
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
        // The recognized MAP3 gives exact two-byte game codes for Hangul
        // and the standard fullwidth Latin glyphs embedded in this BFN.
        const unsigned pairs=read16(b+0x1820+14);
        for(unsigned i=0;i<pairs&&i<hangulCodes.size();++i) {
            const auto* p=b+0x1820+16+i*4;
            const unsigned g=read16(p+2);
            const unsigned code=read16(p);
            if((g>=300&&g<=1703)||(g>=1755&&g<=2700))hangulCodes[hangulCodeCount++]=std::uint16_t(code);
            if(g>=1704&&g<=1754){
                for(unsigned ascii=1;ascii<95;++ascii)if(fullwidthAscii[ascii]==code){
                    fullwidthPresent[ascii]=true;add(g,hangulCount+ascii);break;
                }
            }
        }
        std::sort(hangulCodes.begin(),hangulCodes.begin()+hangulCodeCount);
        std::sort(entries.begin(),entries.begin()+count,[](const Entry& a,const Entry& b){return a.hash<b.hash;});
        return true;
    }
    bool isHangulCode(unsigned code) const {
        return code<=0xffff&&std::binary_search(hangulCodes.begin(),hangulCodes.begin()+hangulCodeCount,std::uint16_t(code));
    }
    int asciiId(unsigned code) const {
        if(code>=0x21&&code<=0x7e)return int(hangulCount+code-0x20);
        for(unsigned i=1;i<95;++i)if(fullwidthPresent[i]&&fullwidthAscii[i]==code)return int(hangulCount+i);
        return -1;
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
inline float asciiMinAdvance(unsigned code,unsigned side) {
    const int id=registry.asciiId(code);
    if(id<0||!(side==8||side==12))return 0.0f;
    unsigned right=0;
    for(unsigned y=0;y<side;++y){
        const unsigned bits=side==8?rows8[id][y]:rows12[id][y];
        for(unsigned x=0;x<side;++x)if(bits&(1u<<(side-1-x)))right=std::max(right,x+1);
    }
    return 24.0f*float(right+1)/float(side);
}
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
