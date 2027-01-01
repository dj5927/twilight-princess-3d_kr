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
inline unsigned i4Offset(unsigned width,unsigned x,unsigned y);
inline unsigned texel(const std::uint8_t* page,unsigned width,unsigned x,unsigned y){
    const auto b=page[i4Offset(width,x,y)];return x&1?b&15:b>>4;
}
struct AtlasGlyph {
    const std::uint8_t* image=nullptr;
    unsigned dimension=0,x=0,y=0,extent=0;
    explicit operator bool() const {return image!=nullptr;}
};
// Map a replacement bitmap into the original visible ink box. Text
// advances, baselines and line positions are deliberately not changed.
struct InkBounds {
    unsigned left=0,top=0,right=0,bottom=0;
    bool valid()const{return right>left&&bottom>top;}
};
inline InkBounds inkBounds(const std::uint8_t* image,unsigned dim,unsigned x,unsigned y,unsigned extent){
    if(!image||!extent||x+extent>dim||y+extent>dim)return {};
    InkBounds box{extent,extent,0,0};
    for(unsigned row=0;row<extent;++row)for(unsigned col=0;col<extent;++col){
        // Ignore very faint antialiasing fringes of the original BFN.
        if(texel(image,dim,x+col,y+row)<3)continue;
        box.left=std::min(box.left,col);box.top=std::min(box.top,row);
        box.right=std::max(box.right,col+1);box.bottom=std::max(box.bottom,row+1);
    }
    return box;
}
// Always choose native pixels, never resample a small font. The 15px
// face has 14px maximum Hangul ink width. The original Korean BFN
// advances 18/24 of its cell; keep that spacing and the original lines.
// Compact dialogue falls back to the original instead of an 8px face.
inline unsigned fixedFace(float width,float height,bool dialogue){
    const float advance=width*0.75f;
    if(dialogue&&advance>=13.75f&&height>=14.5f)return 15;
    if(advance>=10.75f&&height>=11.5f)return 12;
    if(!dialogue&&advance>=7.5f&&height>=7.5f)return 8;
    return 0;
}
constexpr unsigned originalAtlasGlyphs=351, originalAtlasSide=128, originalAtlasCell=32;
constexpr unsigned originalAtlasGroups=(originalAtlasGlyphs+15)/16;
struct OriginalAtlas {
    alignas(32) std::array<std::uint8_t,originalAtlasSide*originalAtlasSide/2> image{};
};

struct Registry {
    std::array<Entry,glyphCount+64> entries{};
    unsigned count{};
    std::array<std::uint16_t,2429> hangulCodes{};
    unsigned hangulCodeCount{};
    std::array<bool,95> fullwidthPresent{};
    std::array<Entry,originalAtlasGlyphs> originalEntries{};
    std::array<OriginalAtlas,originalAtlasGroups> originalAtlases{};
    bool originalReady=false;
    void buildOriginalAtlases(const std::uint8_t* pixels){
        // Original kana/Latin/symbol pages from the user's BFN only. Pack
        // into immutable 4x4 sheets with replicated 4px edges, never
        // thrash one native GPU texture per keyboard character.
        for(unsigned i=0;i<originalAtlasGlyphs;++i){
            const unsigned slot=i<300?i:1704+i-300;
            const auto* source=pixels+slot*originalPageBytes;
            originalEntries[i]={hash(source,originalPageBytes),std::uint16_t(i)};
            auto& sheet=originalAtlases[i/16].image;
            const unsigned x0=(i%4)*originalAtlasCell,y0=((i%16)/4)*originalAtlasCell;
            for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;x+=2){
                const unsigned sy=unsigned(std::clamp(int(y)-4,0,23));
                const unsigned ax=unsigned(std::clamp(int(x)-4,0,23));
                const unsigned bx=unsigned(std::clamp(int(x+1)-4,0,23));
                sheet[i4Offset(originalAtlasSide,x0+x,y0+y)]=
                    std::uint8_t((texel(source,24,ax,sy)<<4)|texel(source,24,bx,sy));
            }
        }
        std::sort(originalEntries.begin(),originalEntries.end(),[](const Entry& a,const Entry& b){return a.hash<b.hash;});
        originalReady=true;
    }
    AtlasGlyph originalGlyph(const void* page) const {
        if(!page||!originalReady)return {};
        const auto h=hash(page,originalPageBytes);
        const auto it=std::lower_bound(originalEntries.begin(),originalEntries.end(),h,
            [](const Entry& a,std::uint64_t b){return a.hash<b;});
        if(it==originalEntries.end()||it->hash!=h)return {};
        const unsigned i=it->id;
        const auto& sheet=originalAtlases[i/16].image;
        const unsigned x=(i%4)*32+4,y=((i%16)/4)*32+4;
        // Verify every source pixel before trusting a hash or duplicate.
        const auto* source=static_cast<const std::uint8_t*>(page);
        for(unsigned sy=0;sy<24;++sy)for(unsigned sx=0;sx<24;++sx)
            if(texel(source,24,sx,sy)!=texel(sheet.data(),originalAtlasSide,x+sx,y+sy))return {};
        return {sheet.data(),originalAtlasSide,x,y,24};
    }
    bool registerBfn(const void* bytes,std::size_t extent) {
        if (!bytes || extent < metadataBytes+originalGlyphs*originalPageBytes) return false;
        const auto* b=static_cast<const std::uint8_t*>(bytes);
        if (bfn::blockCount(bytes,extent)!=9 || hash(bytes,metadataBytes)!=knownMetadata) return false;
        // Both supported Korean BFN resources share the exact table and bitmap
        // order. Read actual local page hashes; never infer from Shift-JIS text.
        if (count) return true;
        const auto* pixels=b+metadataBytes;
        buildOriginalAtlases(pixels);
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
    if(id<0||!(side==8||side==12||side==15))return 0.0f;
    unsigned right=0;
    for(unsigned y=0;y<side;++y){
        const unsigned bits=side==8?rows8[id][y]:side==12?rows12[id][y]:rows15[id][y];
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
        const unsigned row=side==8?rows8[id][y]:side==12?rows12[id][y]:rows15[id][y];
        return ((row>>(side-1-x))&1)?15u:0u;
    };
    for(unsigned y=0;y<width;++y)for(unsigned x=0;x<width;x+=2)
        out[i4Offset(width,x,y)]=std::uint8_t((sample(x,y)<<4)|sample(x+1,y));
}
// 8x8 glyphs per immutable sheet; a character never consumes its own GPU
// cache slot. Generate on first use and never overwrite a live sheet.
constexpr unsigned pixelAtlasGroups=(glyphCount+63)/64;
template<unsigned Side> struct PixelAtlas {
    static_assert(Side==8||Side==12||Side==15);
    static constexpr unsigned cell=Side==8?8:16;
    static constexpr unsigned dimension=cell*8;
    alignas(32) std::array<std::uint8_t,dimension*dimension/2> image{};
    bool ready=false;
    void build(unsigned group){
        image.fill(0);
        std::array<std::uint8_t,128> glyph{};
        for(unsigned i=0;i<64;++i){
            makePage(group*64+i,Side,glyph.data());
            const unsigned x0=(i%8)*cell,y0=(i/8)*cell;
            for(unsigned y=0;y<cell;y+=8)for(unsigned x=0;x<cell;x+=8)
                std::memcpy(image.data()+i4Offset(dimension,x0+x,y0+y),
                            glyph.data()+i4Offset(cell,x,y),32);
        }
        ready=true;
    }
    AtlasGlyph glyph(unsigned id){
        if(id>=glyphCount)return {};
        if(!ready)build(id/64);
        const unsigned i=id%64;
        return {image.data(),dimension,(i%8)*cell,(i/8)*cell,Side};
    }
};
} // namespace dusk::native::krmenu
