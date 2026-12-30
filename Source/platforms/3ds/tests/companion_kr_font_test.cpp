// Synthetic lower-screen test, no copyrighted game assets.
#include "../runtime/lower_canvas.hpp"
#include "../runtime/companion_words.hpp"
#include "../runtime/companion_kr_font.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace dusk::native;
using namespace dusk::native::lower;
int main() {
    assert(canvasReady());
    setScale(1); clearClip();
    static std::uint8_t solid[288], left[288];
    std::fill_n(solid,288,0xff);
    // Left nibble and right nibble differ, detecting a tiled I4 decode failure.
    std::fill_n(left,288,0xf0);
    static FontGlyph wide[3];
    static std::uint16_t lookup[65536];
    wide[0]={solid,0,12,24,24,0,0};
    wide[1]={left,0,24,24,24,0,0};
    wide[2]={solid,0,24,24,24,0,0};
    lookup[0x8140]=1; lookup[0x8141]=2;
    auto& f=gameFont(); f.cellW=24; f.cellH=24; f.ascent=21; f.descent=3;
    f.wideGlyphs=wide; f.wideMap=lookup; f.wideCount=3; f.ready=true;
    const char raw[]="\x81\x40\x81\x41";
    assert(textCharBytes(raw)==2 && textWidth(raw,24)==48);
    drawText(raw,10,30,24,rgba(255,255,255));
    assert(pixels()[9*320+10] != 0 && pixels()[9*320+11] == 0);
    assert(pixels()[9*320+34] != 0);
    char buf[12];
    const auto* cut=cutText(raw,24,60,buf,sizeof(buf)); assert(!std::strcmp(cut,raw));
    const char repeat[]="\x81\x40\x81\x41\x81\x40\x81\x41";
    cut=cutText(repeat,24,60,buf,sizeof(buf));
    assert(!std::strcmp(cut,"\x81\x40..."));
    words::language=words::korean;
    int labels=0;
    for (const auto& e : words::kr::entries) {
        const char* t=words::say(e.english);
        assert(std::strcmp(t,e.english) && textWidth(t,24)>0);
        ++labels;
        for(const char* c=t; *c;) { int n=textCharBytes(c); assert(n>=1&&n<=3); c+=n; }
    }
    assert(labels==49 && textWidth("MAP",24)==48);
    clear(rgba(0,0,0));
    drawText("MAP",10,30,24,rgba(255,255,255));
    assert(std::count_if(pixels(),pixels()+320*240,[](auto px){return px!=0;})>50);
    cut=cutText("COLLECTION",24,60,buf,sizeof(buf)); assert(std::strcmp(cut,""));
    // US/PAL still use single-byte glyphs and their original translation tables.
    f.wideMap=nullptr; f.glyphs['A']={solid,0,12,24,24,0,0};
    words::language=words::english; assert(textCharBytes(raw)==1 && textWidth("A",24)==12);
    std::puts("PASS: I4, two-byte slots, complete-glyph clipping, 49 Korean labels, legacy single-byte text");
}
