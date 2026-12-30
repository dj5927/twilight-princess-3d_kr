"""Assemble offline KR converter and runner staging folders; never copies disc data."""
import argparse
import ast
import hashlib
from pathlib import Path
import shutil
import subprocess

HERE=Path(__file__).resolve().parent
SOURCE=HERE.parents[2]
TOOLS=SOURCE/"Tools/3ds"
READY=("decode","inspect","etc-encoder","mesh_levels","cook_models","image_bank_build","data_twilight")


def imported():
    waiting=["data_twilight"]; found=set()
    while waiting:
        name=waiting.pop()
        path=TOOLS/(name+".py")
        if path in found or not path.is_file():
            continue
        found.add(path)
        for node in ast.walk(ast.parse(path.read_text(encoding="utf-8-sig"))):
            if isinstance(node,ast.Import):
                waiting.extend(a.name for a in node.names)
            elif isinstance(node,ast.ImportFrom) and node.module:
                waiting.append(node.module)
    return sorted(found)


def copy(src,dest):
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(src,dest)


def manifest(folder):
    rows=[]
    for p in sorted(folder.rglob("*")):
        if p.is_file() and p.name!="SHA256SUMS.txt":
            with p.open("rb") as f:
                rows.append(f"{hashlib.file_digest(f,'sha256').hexdigest()}  {p.relative_to(folder).as_posix()}")
    (folder/"SHA256SUMS.txt").write_text("\n".join(rows)+"\n",encoding="utf8")


def main(a):
    pc=a.stage/"Twilight-Princess-3D-KR-Converter-Windows-x64"
    runner=a.stage/"Twilight-Princess-3D-KR-3DS"
    if pc.exists() or runner.exists():
        raise SystemExit("Use a new staging directory")
    # Copy only the redistribution-ready components, not stock Forge's shell.
    pc.mkdir(parents=True);runner.mkdir()
    for name in ("converter.py","Start-Converter.cmd","README-PC.txt"):
        copy(HERE/name,pc/name)
    for source in imported():
        copy(source,pc/"backend"/source.relative_to(SOURCE))
    for name in ("Source/platforms/3ds/native/cooked_model.hpp","Source/src/d/actor/d_flower.inc","Source/src/d/actor/d_grass.inc"):
        copy(SOURCE/name,pc/"backend"/name)
    for name in READY:
        copy(a.programs/(name+".exe"),pc/"backend/programs"/(name+".exe"))
    rt=a.backend/"python"
    for name in ("python.exe","pythonw.exe","python3.dll","python313.dll","vcruntime140.dll","vcruntime140_1.dll","LICENSE.txt"):
        copy(rt/name,pc/"runtime"/name)
    for name in ("DLLs","Lib","tcl"):
        shutil.copytree(rt/name,pc/"runtime"/name,ignore=shutil.ignore_patterns("__pycache__","site-packages","ensurepip","*.pyc","*.lib","*.pdb"))
    copy(a.backend/"nodtool.exe",pc/"nodtool.exe")
    shutil.copytree(a.backend/"nodtool-licenses",pc/"licenses/nod")
    shutil.copytree(a.backend/"zeldatp/licenses",pc/"licenses/converter")
    if a.python_notices:
        shutil.copytree(a.python_notices,pc/"licenses/python")
    copy(SOURCE/"LICENSE.md",pc/"licenses/port-CC0.md")
    copy(HERE/"PROVENANCE.txt",pc/"PROVENANCE.txt")
    sd=runner/"3ds/zeldatp"
    copy(a.runner,sd/"zeldatp.3dsx")
    (sd/"kr-companion.txt").write_text("kr\n",encoding="ascii")
    if a.cia:
        copy(a.cia,runner/"Twilight-Princess-3D-KR.cia")
    if a.runner_notices:
        shutil.copytree(a.runner_notices,runner/"licenses/linked-dependencies")
    for name in ("LICENSE.md","Source/extern/aurora/LICENSE","Source/platforms/3ds/vendor/opendsp/LICENSE","Source/platforms/3ds/vendor/opendsp/LICENSE.minimp3","Source/platforms/3ds/runtime/companion_kr_galmuri.OFL.md"):
        copy(SOURCE/name,runner/"licenses"/(name.replace("/","_")))
    copy(HERE/"README-3DS.txt",runner/"README.txt")
    for folder in (pc,runner):
        revision=subprocess.check_output(["git","-C",str(SOURCE),"rev-parse","HEAD"],text=True).strip()
        (folder/"SOURCE.txt").write_text("Source: https://github.com/dj5927/twilight-princess-3d_kr\nRevision: "+revision+"\nUpstream: https://github.com/EstebanPdN/twilight-princess-3d\n",encoding="utf8")
        manifest(folder)
    print(pc); print(runner)


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--stage",type=Path,required=True)
    p.add_argument("--backend",type=Path,required=True,help="authorized Forge release backend with standalone Python/nodtool/licenses")
    p.add_argument("--programs",type=Path,required=True,help="matching rebuilt Windows native programs")
    p.add_argument("--runner",type=Path,required=True)
    p.add_argument("--cia",type=Path)
    p.add_argument("--python-notices",type=Path)
    p.add_argument("--runner-notices",type=Path)
    main(p.parse_args())
