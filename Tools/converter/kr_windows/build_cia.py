"""Build a separate KR homebrew CIA from the exact compiled ELF, no ROMFS."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

from PIL import Image, ImageDraw, ImageFont

SOURCE=Path(__file__).resolve().parents[3]
TITLE_ID=0x000400000D592700
VERSION=1031
SHORT="Twilight Princess 3D KR"
LONG="Korean Edition - New 3DS homebrew"


def artwork(out):
    # Original geometric design. No game artwork or music is copied.
    for w,h,name in ((256,128,"banner.png"),(48,48,"icon.png")):
        im=Image.new("RGB",(w,h),(13,25,23));d=ImageDraw.Draw(im)
        border=max(2,w//64)
        d.rounded_rectangle((border,border,w-1-border,h-1-border),radius=max(4,w//24),outline=(211,173,92),width=border)
        if w==48:
            d.polygon(((24,6),(40,34),(8,34)),fill=(46,92,78),outline=(211,173,92))
            font=ImageFont.load_default(size=12)
            d.text((24,23),"TP",font=font,fill="white",anchor="mm")
            d.text((24,39),"KR",font=ImageFont.load_default(size=9),fill=(239,209,145),anchor="mm")
        else:
            d.polygon(((34,18),(60,64),(8,64)),fill=(46,92,78),outline=(211,173,92),width=2)
            d.text((34,48),"TP",font=ImageFont.load_default(size=18),fill="white",anchor="mm")
            d.text((158,35),"TWILIGHT",font=ImageFont.load_default(size=21),fill=(244,230,190),anchor="mm")
            d.text((158,59),"PRINCESS 3D",font=ImageFont.load_default(size=20),fill=(244,230,190),anchor="mm")
            d.rounded_rectangle((80,82,235,103),radius=5,fill=(37,74,64))
            d.text((158,92),"KOREAN EDITION",font=ImageFont.load_default(size=13),fill="white",anchor="mm")
        im.save(out/name)
    with wave.open(str(out/"silence.wav"),"wb") as f:
        f.setnchannels(1);f.setsampwidth(2);f.setframerate(32000);f.writeframes(bytes(16000))


def main(a):
    out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
    artwork(out)
    template=(SOURCE/"Source/platforms/3ds/dusklight-startup.rsf").read_text()
    template=template.replace('Title: "DuskBoot"','Title: "TP3DKR"').replace('ProductCode: "CTR-P-DKDG"','ProductCode: "CTR-P-TPKR"').replace('UniqueId: 0xD0510','UniqueId: 0xD5927').replace('RemasterVersion: 1','RemasterVersion: '+str(VERSION))
    rsf=out/"kr.rsf";rsf.write_text(template)
    smdh=out/"kr.smdh";bnr=out/"kr.bnr";cxi=out/"kr.cxi";cia=out/"Twilight-Princess-3D-KR.cia"
    def run(*cmd):subprocess.run([str(x) for x in cmd],check=True)
    run(sys.executable,"-I",SOURCE/"Tools/3ds/memory_budget.py",a.elf,"--rsf",rsf)
    run(a.bannertool,"makesmdh","-s",SHORT,"-l",LONG,"-p","SET MAN / EstebanPdN","-i",out/"icon.png","-f","visible,recordusage,new3ds,allow3d","-r","regionfree","-o",smdh)
    run(a.bannertool,"makebanner","-i",out/"banner.png","-a",out/"silence.wav","-o",bnr)
    run(a.makerom,"-f","ncch","-o",cxi,"-rsf",rsf,"-elf",a.elf,"-icon",smdh,"-banner",bnr)
    run(a.makerom,"-f","cia","-o",cia,"-content",str(cxi)+":0:0","-major","1","-minor","0","-micro","7")
    sys.path.insert(0,str(SOURCE/"Tools/3ds"))
    import verify_diagnostic_package as verify
    verify.TITLE_ID=TITLE_ID
    result=verify.verify(cia,cxi,smdh,iteration=VERSION,short_title=SHORT,long_title=LONG)
    # The build code in the guest log must describe this exact ELF, not just
    # an internally consistent CIA left over from a previous build.
    from build_identity import image, code_hash
    expected=image(a.elf.read_bytes())
    result["expected_build_code"]=f"{code_hash(expected):016x}"
    result["code_image_matches_elf"]=None
    if a.ctrtool:
        with tempfile.TemporaryDirectory(prefix="kr-code-",dir=out) as temp:
            run(a.ctrtool,"-q","--ncch=0","--exefsdir="+temp,"--decompresscode",cia)
            actual=(Path(temp)/"code.bin").read_bytes()[:len(expected)]
            if actual != expected:
                raise RuntimeError("CIA executable does not match the ELF build")
            result["code_image_matches_elf"]=True
    (out/"cia-verification.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--elf",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--makerom",type=Path,required=True)
    p.add_argument("--bannertool",type=Path,required=True)
    p.add_argument("--ctrtool",type=Path,help="Extract CIA code and compare it byte-for-byte with the ELF")
    main(p.parse_args())

