#!/usr/bin/env python3
"""Generate only the port's Korean UI labels from Galmuri7 and Galmuri11 (SIL OFL).
No game assets are included. Pass the original BDF from the Galmuri repository:
https://github.com/quiple/galmuri/tree/main/dist
"""
import argparse
import hashlib
from pathlib import Path
import re

LABELS = {
    "COLLECTION": "\uc218\uc9d1",
    "MAP": "\uc9c0\ub3c4",
    "ITEMS": "\uc544\uc774\ud15c",
    "Info": "\uc124\uba85",
    "Back": "\ub4a4\ub85c",
    "< Overview": "< \ubaa9\ub85d",
    "< Back": "< \ub4a4\ub85c",
    "Warp": "\uc6cc\ud504",
    "Floors": "\uce35 \uc120\ud0dd",
    "Reset": "\ucd08\uae30\ud654",
    "Scent": "\ub0c4\uc0c8",
    "Poe": "\ud3ec\uc6b0",
    "Tears": "\ub208\ubb3c",
    "Species": "\uc885\ub958",
    "Caught": "\uc7a1\uc740 \uc218",
    "Record": "\uae30\ub85d",
    "No letters yet.": "\ud3b8\uc9c0\uac00 \uc5c6\uc2b5\ub2c8\ub2e4.",
    "Mirror Shards": "\uac70\uc6b8 \uc870\uac01",
    "Fused Shadows": "\uadf8\ub9bc\uc790 \uacb0\uc815\uc11d",
    "Loading map...": "\uc9c0\ub3c4 \ubd88\ub7ec\uc624\ub294 \uc911...",
    "Loading floor map...": "\uce35 \uc9c0\ub3c4 \ubd88\ub7ec\uc624\ub294 \uc911...",
    "No map for this area": "\uc774 \uc9c0\uc5ed\uc758 \uc9c0\ub3c4\uac00 \uc5c6\uc2b5\ub2c8\ub2e4",
    "View Map on Main Screen": "\uc0c1\ub2e8 \ud654\uba74\uc5d0\uc11c \uc9c0\ub3c4 \ubcf4\uae30",
    "Close the menu to equip": "\uba54\ub274\ub97c \ub2eb\uace0 \uc7a5\ucc29\ud558\uc138\uc694",
    "Wolf Link can't use items": "\ub291\ub300 \uc0c1\ud0dc\uc5d0\uc11c\ub294 \uc0ac\uc6a9 \ubd88\uac00",
    "This item only goes on X or Y": "X \ub610\ub294 Y\uc5d0\ub9cc \uc7a5\ucc29 \uac00\ub2a5",
    "Slot I cleared": "I \uc2ac\ub86f \ud574\uc81c",
    "Slot II cleared": "II \uc2ac\ub86f \ud574\uc81c",
    "Bound to slot I": "I \uc2ac\ub86f\uc5d0 \uc9c0\uc815",
    "Bound to slot II": "II \uc2ac\ub86f\uc5d0 \uc9c0\uc815",
    "Equipped %s": "\uc7a5\ucc29: %s",
    "< COLLECTION": "< \uc218\uc9d1",
    "Can't change gear as a wolf": "\ub291\ub300 \uc0c1\ud0dc\uc5d0\uc11c\ub294 \uc7a5\ube44 \ubcc0\uacbd \ubd88\uac00",
    "Can't change gear while a menu is open": "\uba54\ub274\ub97c \ub2eb\uace0 \uc7a5\ube44\ub97c \ubcc0\uacbd\ud558\uc138\uc694",
    "Can't warp from here": "\uc5ec\uae30\uc11c\ub294 \uc6cc\ud504\ud560 \uc218 \uc5c6\uc2b5\ub2c8\ub2e4",
    "gear": "\uc7a5\ube44",
    "Drag an item onto X, Y, I or II": "\uc544\uc774\ud15c\uc744 X, Y, I, II\ub85c \ub04c\uae30",
    "Press any button": "\uc544\ubb34 \ubc84\ud2bc\uc774\ub098 \ub204\ub974\uc138\uc694",
    "Golden Bugs": "\ud669\uae08 \ubc8c\ub808",
    "Fish Journal": "\ub09a\uc2dc \uae30\ub85d",
    "Hidden Skills": "\ube44\uae30",
    "Mail": "\ud3b8\uc9c0",
    "Skill One": "\uccab \ubc88\uc9f8 \ube44\uae30",
    "Skill Two": "\ub450 \ubc88\uc9f8 \ube44\uae30",
    "Skill Three": "\uc138 \ubc88\uc9f8 \ube44\uae30",
    "Skill Four": "\ub124 \ubc88\uc9f8 \ube44\uae30",
    "Skill Five": "\ub2e4\uc12f \ubc88\uc9f8 \ube44\uae30",
    "Skill Six": "\uc5ec\uc12f \ubc88\uc9f8 \ube44\uae30",
    "Last Skill": "\ub9c8\uc9c0\ub9c9 \ube44\uae30"
}
def cpp(s):
    return '"' + s.replace('\\','\\\\').replace('"','\\"') + '"'
def read_bdf(fontpath, font_sha, chars, side):
    data=fontpath.read_bytes()
    actual=hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
    if actual!=font_sha:
        raise ValueError(f'Use the pinned {fontpath.name} (Git blob SHA {font_sha})')
    wanted={ord(c) for c in chars}
    glyphmap={}
    for block in data.decode('utf-8').split('STARTCHAR ')[1:]:
        m=re.search(r'^ENCODING (\d+)',block,re.M)
        if not m or int(m[1]) not in wanted: continue
        code=int(m[1])
        w,h,xoff,yoff=map(int,re.search(r'^BBX (.*)$',block,re.M)[1].split())
        rows=block.split('BITMAP\n',1)[1].split('ENDCHAR',1)[0].strip().splitlines()
        advance,dy=map(int,re.search(r'^DWIDTH (.*)$',block,re.M)[1].split())
        # Galmuri's Hangul is a fixed advance grid. BBX offsets locate ink
        # relative to the pen and baseline, not relative to its own center.
        # Reserve the last native row for descent: 7/11px glyphs start at row 0.
        # Shorter glyphs such as U+ADF8 and U+B3C4 have yoff=1, so their
        # top stays aligned and their bottom stays one pixel above the baseline.
        ox=xoff; oy=side-1-(h+yoff)
        assert (code<127 or advance==side) and dy==0 and len(rows)==h
        # Latin descenders in Galmuri11 extend one pixel outside the cell.
        # Keep all ink and remember its draw-time vertical displacement.
        shift=max(0,oy+h-side)
        oy-=shift
        assert 0<=ox<=side-w and 0<=oy<=side-h and 0<=advance<=side
        cell=[[0]*side for _ in range(side)]
        for y,row in enumerate(rows):
            bits=int(row,16); width=len(row)*4
            for x in range(w):
                cell[oy+y][ox+x]=15 if bits & (1<<(width-1-x)) else 0
        assert code==32 or any(any(r) for r in cell)
        glyphmap[code]=(cell,advance,shift)
    if wanted != set(glyphmap):
        raise ValueError(f'Missing characters: {wanted-set(glyphmap)}')
    return glyphmap

def run(font8, font12, out):
    chars=sorted({c for s in LABELS.values() for c in s if ord(c)>127})
    if len(chars)>256: raise ValueError('Label alphabet exceeds one-byte ID')
    ids={c:i for i,c in enumerate(chars)}
    all_chars=chars+[chr(c) for c in range(32,127)]
    def encoded(s):
        return ''.join(('""\\xff""%02X'%ids[c]) if c in ids else c.replace('\\','\\\\').replace('"','\\"') for c in s)
    w=['#pragma once', '// Generated by Tools/3ds/generate_kr_companion_font.py; Galmuri7/11 OFL.', 'namespace dusk::native::words::kr {', 'struct Entry { const char* english; const char* korean; };', 'inline constexpr Entry entries[] = {']
    w += ['    {'+cpp(e)+', "'+encoded(k)+'"},' for e,k in LABELS.items()]
    w += ['};','}']
    (out/'companion_kr_words.hpp').write_text('\n'.join(w)+'\n',encoding='ascii')
    g=['#pragma once','// Generated 24x24 GX I4 coverage masks, Galmuri7/11, SIL OFL 1.1.', '#include "lower_canvas.hpp"', 'namespace dusk::native::lower::kr {']
    for path,sha,side in [(font8,'edf776e505acada00ffd54f4e182da198ee3cba8',8),(font12,'ca3559096d401f53e54724b24271ea0681ce7779',12)]:
        glyphmap=read_bdf(path,sha,all_chars,side)
        factor=24//side
        g += [f'inline constexpr std::uint8_t tiles{side}[{len(all_chars)}][288] = {{']
        for c in all_chars:
            cell,_,_=glyphmap[ord(c)]
            v=[]
            for ty in range(0,24,8):
                for tx in range(0,24,8):
                    for y in range(ty,ty+8):
                        for x in range(tx,tx+8,2):
                            v.append((cell[y//factor][x//factor]<<4)|cell[y//factor][(x+1)//factor])
            assert len(v)==288
            g.append('    {'+','.join(map(str,v))+'},')
        g += ['};', f'inline constexpr FontGlyph glyphs{side}[] = {{']
        for i,c in enumerate(all_chars):
            _,advance,shift=glyphmap[ord(c)]
            g.append(f'    {{tiles{side}[{i}], 0, {advance*factor}, 24, 24, 0, 0, {shift*factor}}},')
        g += ['};']
    g += [f'inline constexpr int count = {len(chars)};', '}']
    (out/'companion_kr_font.hpp').write_text('\n'.join(g)+'\n',encoding='ascii')
    print(f'{len(LABELS)} labels; {len(all_chars)} glyphs per tier; {len(all_chars)*288*2} bytes packed')
if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--font8',type=Path,required=True)
    parser.add_argument('--font12',type=Path,required=True)
    parser.add_argument('--output',type=Path,default=Path(__file__).resolve().parents[2]/'Source/platforms/3ds/runtime')
    args=parser.parse_args();run(args.font8,args.font12,args.output)
