#include "../runtime/kr_menu_font.hpp"
#include <cassert>
#include <cstdio>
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
    Registry local;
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
    std::puts("PASS 2445 Korean/ASCII pixel glyphs, 8/12 pixel masks, mapping boundaries, ambiguous source fallback");
}
