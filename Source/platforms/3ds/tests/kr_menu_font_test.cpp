#include "../runtime/kr_menu_font.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <vector>
using namespace dusk::native::krmenu;
static unsigned sample(const std::uint8_t* page,unsigned width,unsigned x,unsigned y) {
    const auto byte=page[i4Offset(width,x,y)];
    return (x&1)?byte&15:byte>>4;
}
int main(){
    assert(hangulSlot(0)==300&&hangulSlot(1403)==1703&&hangulSlot(1404)==1755&&hangulSlot(2349)==2700);
    std::array<std::uint8_t,128> out;
    for(unsigned id=0;id<glyphCount;++id)for(unsigned side:{8u,12u}) {
        out.fill(0xcc);
        makePage(id,side,out.data());
        const unsigned width=side==8?8:16;
        for(unsigned y=0;y<width;++y)for(unsigned x=0;x<width;++x){
            unsigned expect=0;
            if(x<side&&y<side){
                const unsigned bits=side==8?rows8[id][y]:rows12[id][y];
                expect=((bits>>(side-1-x))&1)?15:0;
            }
            assert(sample(out.data(),width,x,y)==expect);
        }
    }
    // Every generated atlas tile must be byte-exact, including the last
    // partially occupied group. The stable texture is shared by 64 glyphs.
    for(unsigned group=0;group<pixelAtlasGroups;++group){
        PixelAtlas<8> a;PixelAtlas<12> b;
        for(unsigned i=group*64;i<std::min((group+1)*64,glyphCount);++i){
            for(unsigned side:{8u,12u}){
                const auto g=side==8?a.glyph(i):b.glyph(i);
                assert(g&&g.extent==side);
                makePage(i,side,out.data());
                for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x)
                    assert(sample(g.image,g.dimension,g.x+x,g.y+y)==sample(out.data(),side==8?8:16,x,y));
            }
        }
    }
    // A 12px replacement fitted to the original BFN ink must retain both
    // original edges. This is independent of the authored display scale.
    for(unsigned id=0;id<glyphCount;++id){
        makePage(id,12,out.data());
        const auto dst=inkBounds(out.data(),16,0,0,12);
        const InkBounds src{2,1,21,23};
        const auto f=fitInk(src,24,dst,12);
        if(!dst.valid()){assert(!f.valid);continue;}
        assert(f.valid);
        assert(std::abs(f.x+f.w*float(dst.left)/12-float(src.left)/24)<1e-5f);
        assert(std::abs(f.x+f.w*float(dst.right)/12-float(src.right)/24)<1e-5f);
        assert(std::abs(f.y+f.h*float(dst.top)/12-float(src.top)/24)<1e-5f);
        assert(std::abs(f.y+f.h*float(dst.bottom)/12-float(src.bottom)/24)<1e-5f);
    }
    Registry local;
    std::vector<std::uint8_t> original(originalGlyphs*originalPageBytes);
    for(unsigned id=0;id<originalGlyphs;++id){
        auto* page=original.data()+id*originalPageBytes;
        for(unsigned j=0;j<originalPageBytes;++j)
            page[j]=std::uint8_t(id*31u+j*19u+(id>>8)*7u);
        page[0]=std::uint8_t(id);page[1]=std::uint8_t(id>>8);
    }
    local.buildOriginalAtlases(original.data());
    for(unsigned i=0;i<originalAtlasGlyphs;++i){
        const auto* page=original.data()+(i<300?i:1704+i-300)*originalPageBytes;
        const auto g=local.originalGlyph(page);assert(g&&g.extent==24);
        for(unsigned y=0;y<24;++y)for(unsigned x=0;x<24;++x)
            assert(sample(g.image,g.dimension,g.x+x,g.y+y)==sample(page,24,x,y));
        // Replicate the original edges so filtered glyphs never sample
        // their neighbours inside an atlas.
        assert(sample(g.image,g.dimension,g.x-1,g.y)==sample(page,24,0,0));
        assert(sample(g.image,g.dimension,g.x+24,g.y+23)==sample(page,24,23,23));
    }
    local.hangulCodes[0]=0x8140;local.hangulCodes[1]=0x889f;local.hangulCodeCount=2;
    assert(local.isHangulCode(0x8140)&&local.isHangulCode(0x889f));
    assert(!local.isHangulCode(0x8141)&&!local.isHangulCode(0x10000));
    local.fullwidthPresent[19]=true;
    assert(local.asciiId(0x8252)==int(hangulCount+19));
    assert(local.asciiId(0x8253)==-1);
    assert(local.asciiId(0x33)==int(hangulCount+19));
    std::array<std::uint8_t,originalPageBytes> fake{};
    assert(!local.registerBfn(fake.data(),fake.size()));
    assert(local.find(fake.data())==-1);
    const auto h=hash(fake.data(),fake.size());
    local.entries[0]={h,1};local.count=1;assert(local.find(fake.data())==1);
    local.entries[1]={h,2};local.count=2;assert(local.find(fake.data())==-1);
    std::puts("PASS 2445 Korean/ASCII pixel glyphs, atlas masks, 351 original keyboard glyphs and padding, mapping boundaries and fallback");
}
