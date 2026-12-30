// Synthetic lower-screen test, no copyrighted game assets.
#include "../runtime/lower_canvas.hpp"
#include "../runtime/companion_words.hpp"
#include "../runtime/companion_kr_font.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cmath>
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
    // Exact lower LCD scaling: the 12px pixel font must retain only fully
    // black/white coverage (no resampling fringe), centered on a common row.
    constexpr float k = 320.0f / 597.333f;
    setScale(k);
    clear(rgba(0,0,0));
    drawText("MAP",160/k,centeredTextBaseline(225/k,22.4f),22.4f,rgba(255,255,255),alignCenter);
    int x0=320,x1=0,y0=240,y1=0;
    for(int y=0;y<240;++y)for(int x=0;x<320;++x) {
        auto px=pixels()[y*320+x];
        assert(px==0 || px==0xffffff);
        if(px){x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
    }
    assert(x1-x0+1>=20 && x1-x0+1<=24);
    assert(y1-y0+1>=10 && y1-y0+1<=12);
    assert(x0+x1>=316 && x0+x1<=323 && y0+y1>=447 && y0+y1<=452);
    std::printf("PASS sharp native 12px centered mask: x=%d..%d y=%d..%d\n",x0,x1,y0,y1);
    clear(rgba(0,0,0));
    drawText("MAP",160/k,centeredTextBaseline(225/k,14.933f),14.933f,rgba(255,255,255),alignCenter);
    x0=320;x1=0;y0=240;y1=0;
    for(int y=0;y<240;++y)for(int x=0;x<320;++x) {
        auto px=pixels()[y*320+x];
        assert(px==0 || px==0xffffff);
        if(px){x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
    }
    assert(x1-x0+1>=13 && x1-x0+1<=16);
    assert(y1-y0+1>=6 && y1-y0+1<=8);
    assert(x0+x1>=316 && x0+x1<=323 && y0+y1>=447 && y0+y1<=452);
    std::printf("PASS sharp native 8px centered mask: x=%d..%d y=%d..%d\n",x0,x1,y0,y1);

    // MAP contains two Hangul glyphs with different BBX heights (ji/do).
    // ITEMS has 11/10/10-width ink (a/i/tem). Their pen origins and
    // top rows must agree; centering each cropped bitmap breaks both.
    for (const int side : {8, 12}) {
        const float size = side/k;
        const int start=24, topRow=100;
        for (const char* label : {"MAP", "ITEMS"}) {
            clear(rgba(0,0,0));
            drawText(label,start/k, (topRow + 21.0f * side/24)/k,size,rgba(255,255,255));
            int cells = label[0]=='M' ? 2 : 3;
            assert(std::abs(textWidth(label,size)*k-side*cells)<0.01f);
            for(int i=0;i<cells;++i) {
                int minY=240, maxY=-1, minX=320;
                for(int y=topRow;y<topRow+side;++y)for(int x=start+i*side;x<start+(i+1)*side;++x) {
                    if(pixels()[y*320+x]) {minY=std::min(minY,y);maxY=std::max(maxY,y);minX=std::min(minX,x);}
                }
                assert(minY==topRow);
                // do is one row shorter with a +1 BDF vertical offset.
                assert(maxY==topRow+side-2-((cells==2 && i==1)?1:0));
                assert(minX==start+i*side);
            }
        }
    }
    std::puts("PASS: MAP and ITEMS follow BDF baseline and fixed pen grid at both native sizes");

    for(int side:{8,12}) {
        const float size=side/k; const int x=20,y=100;
        assert(std::abs(textWidth("01 A",size)*k-(side==8?17:27))<0.01f);
        // All printable ASCII slots, including punctuation, use the same BDF tier.
        for(int c=32;c<127;++c) {
            const auto& g=side==8 ? kr::glyphs8[kr::count+c-32] : kr::glyphs12[kr::count+c-32];
            char ch[2]={char(c),0};
            assert(std::abs(textWidth(ch,size)*k-g.advance*side/24.0f)<0.01f);
            clear(rgba(0,0,0));
            drawText(ch,x/k,(y+21.0f*side/24)/k,size,rgba(255,255,255));
            int count=0,maxY=-1;
            for(int yy=y;yy<y+side+2;++yy)for(int xx=x;xx<x+side;++xx) {
                auto px=pixels()[yy*320+xx];assert(px==0||px==0xffffff);
                if(px){++count;maxY=yy;}
            }
            assert(c==32 ? count==0 : count>0);
            if(c=='j' && side==12)assert(maxY==y+side);
        }
    }
    std::puts("PASS: 95 printable ASCII glyphs per tier; exact advances, descenders and binary coverage");

    setScale(1);

    // US/PAL still use single-byte glyphs and their original translation tables.
    f.wideMap=nullptr; f.glyphs['A']={solid,0,12,24,24,0,0};
    words::language=words::english; assert(textCharBytes(raw)==1 && textWidth("A",24)==12);
    std::puts("PASS: I4, two-byte slots, complete-glyph clipping, 49 Korean labels, legacy single-byte text");
}
