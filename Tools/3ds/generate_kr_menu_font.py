#!/usr/bin/env python3
"""Generate compact pixel masks for the KS X 1001 Hangul set and ASCII.
Only original OFL Galmuri glyphs are included, not any game font/res data.
The menu renderer keeps the original font's layout widths and code mapping.
"""
from pathlib import Path
import argparse
import hashlib
import re

FONTS = {
    8: "edf776e505acada00ffd54f4e182da198ee3cba8",
    12: "ca3559096d401f53e54724b24271ea0681ce7779",
    15: "cfb9821a9e43aee61e40573103be7e73aa266d25",
}

def read_masks(path, side, chars):
    data = path.read_bytes()
    signature = hashlib.sha1(b"blob "+str(len(data)).encode()+b"\0"+data).hexdigest()
    if signature != FONTS[side]:
        raise ValueError("Unexpected Galmuri BDF version: " + path.name)
    wanted = {ord(c) for c in chars}
    masks = {}
    for block in data.decode("utf-8").split("STARTCHAR ")[1:]:
        match = re.search(r"^ENCODING (\d+)",block,re.M)
        if not match or int(match[1]) not in wanted:
            continue
        code = int(match[1])
        w,h,xoff,yoff = map(int,re.search(r"^BBX (.*)$",block,re.M)[1].split())
        rows = block.split("BITMAP\n",1)[1].split("ENDCHAR",1)[0].strip().splitlines()
        assert len(rows)==h
        ox = max(0,min(xoff,side-w))
        oy = max(0,min(side-1-h-yoff,side-h))
        cell = [[0]*side for _ in range(side)]
        for y,row in enumerate(rows):
            bits=int(row,16)
            for x in range(w):
                if 0<=ox+x<side and 0<=oy+y<side and bits & (1<<(len(row)*4-1-x)):
                    cell[oy+y][ox+x]=1
        masks[code]=cell
    assert set(masks)==wanted
    return masks

def main(args):
    chars = [bytes((a, b)).decode("euc_kr")
             for a in range(0xb0, 0xc9) for b in range(0xa1, 0xff)]
    assert len(chars) == 2350 and len(set(chars)) == 2350
    chars += [chr(c) for c in range(32, 127)]
    lines = ["#pragma once", "// Generated from Galmuri7, Galmuri11 and Galmuri14 (SIL OFL 1.1).",
             "// KS X 1001 Hangul order followed by ASCII 0x20..0x7e.",
             "#include <cstdint>", "namespace dusk::native::krmenu {",
             "inline constexpr unsigned hangulCount=2350, glyphCount=2445;"]
    for side, path in ((8, args.font8), (12, args.font12), (15, args.font15)):
        masks = read_masks(path,side,chars)
        type_name = "std::uint8_t" if side == 8 else "std::uint16_t"
        lines.append(f"inline constexpr {type_name} rows{side}[glyphCount][{side}] = {{")
        for ch in chars:
            cell = masks[ord(ch)]
            # Restore the descent in the original cell, but avoid clipping a
            # descender. The font's pen width is still the game's original.
            vals = []
            for y in range(side):
                row = cell[y]
                vals.append(sum((v!=0) << (side-1-x) for x,v in enumerate(row)))
            lines.append("    {" + ",".join(hex(v) for v in vals) + "},")
        lines.append("};")
    lines.append("}")
    args.output.write_text("\n".join(lines)+"\n",encoding="ascii")

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--font8",type=Path,required=True)
    p.add_argument("--font12",type=Path,required=True)
    p.add_argument("--font15",type=Path,required=True)
    p.add_argument("--output",type=Path,default=Path(__file__).resolve().parents[2]/"Source/platforms/3ds/runtime/kr_menu_glyphs.hpp")
    main(p.parse_args())
