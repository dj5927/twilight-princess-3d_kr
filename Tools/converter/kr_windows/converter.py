#!/usr/bin/env python3
"""Offline Windows frontend for the matching Twilight Princess 3D KR backend."""
import argparse
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import tempfile
import threading

ROOT = Path(__file__).resolve().parent
BACKEND = ROOT / "backend"
PYTHON = ROOT / "runtime" / "python.exe"
NODTOOL = ROOT / "nodtool.exe"
GB = 1024 ** 3
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)


class Cancelled(Exception):
    pass


def preflight(iso):
    with iso.open("rb") as f:
        head = f.read(0x440)
    if len(head) < 0x440 or head[0x1c:0x20] != bytes.fromhex("c2339f3d"):
        raise ValueError("GameCube ISO 파일이 아니거나 파일이 손상되었습니다.")
    if head[:6] != b"GZ2J01" or head[6:8] != b"\0\0":
        raise ValueError("일본판 GZ2J01 리비전 0 기반의 한글패치판만 지원합니다.")


class Converter:
    def __init__(self, notify):
        self.notify = notify
        self.cancelled = threading.Event()
        self.lock = threading.Lock()
        self.process = None

    def cancel(self):
        self.cancelled.set()
        with self.lock:
            p = self.process
            if p is not None and p.poll() is None:
                # Kill only the child tree created for this conversion.
                subprocess.run([str(Path(os.environ["SystemRoot"]) / "System32/taskkill.exe"),
                                "/PID", str(p.pid), "/T", "/F"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               creationflags=NO_WINDOW)
                if p.poll() is None:
                    p.kill()

    def step(self, cmd, json_progress=False):
        with self.lock:
            if self.cancelled.is_set():
                raise Cancelled()
            p = subprocess.Popen([str(x) for x in cmd], stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, encoding="utf-8", errors="replace",
                                 creationflags=NO_WINDOW, cwd=str(BACKEND))
            self.process = p
        last = []
        completed = False
        try:
            for line in p.stdout:
                line = line.strip()
                if not line:
                    continue
                last.append(line)
                last = last[-12:]
                if json_progress:
                    try:
                        event = json.loads(line)
                        if event.get("event") == "progress":
                            n = int(event.get("completed", 0))
                            self.notify("progress", min(98, 8 + n * 90 // 100), event.get("message", ""))
                            continue
                        if event.get("event") == "complete":
                            completed = True
                            continue
                    except (ValueError, TypeError, AttributeError):
                        pass
                self.notify("log", 0, line)
            rc = p.wait()
            if self.cancelled.is_set():
                raise Cancelled()
            if rc or (json_progress and not completed):
                raise RuntimeError("변환에 실패했습니다.\n" + "\n".join(last[-5:]))
        except KeyboardInterrupt:
            self.cancel()
            raise
        finally:
            with self.lock:
                self.process = None
            p.stdout.close()

    def run(self, source, output_dir, jobs=4, inspect_only=False):
        source = Path(source).resolve(strict=True)
        output_dir = Path(output_dir).resolve(strict=True)
        if not source.is_file() or source.suffix.lower() not in (".iso", ".rvz"):
            raise ValueError("ISO 또는 RVZ 파일을 선택해 주세요.")
        if not output_dir.is_dir():
            raise ValueError("저장할 폴더를 선택해 주세요.")
        output = output_dir / "data.twilight"
        if not inspect_only and output.exists():
            raise FileExistsError("data.twilight가 이미 있습니다. 기존 파일은 건드리지 않습니다.")
        if source.suffix.lower() == ".iso":
            preflight(source)
        free = shutil.disk_usage(output_dir).free
        needed = (2 if inspect_only else 10) * GB
        if free < needed:
            raise ValueError(f"저장 드라이브의 빈 공간이 부족합니다. 최소 {needed//GB}GB 필요합니다.")
        with tempfile.TemporaryDirectory(prefix=".tp-kr-", dir=output_dir) as folder:
            work = Path(folder)
            iso = source
            if source.suffix.lower() == ".rvz":
                self.notify("progress", 2, "RVZ 파일을 ISO로 변환 중")
                iso = work / "expanded.iso"
                self.step([NODTOOL, "convert", source, iso])
            preflight(iso)
            if self.cancelled.is_set():
                raise Cancelled()
            if inspect_only:
                self.notify("progress", 100, "GZ2J01 리비전 0 확인 완료")
                return None
            self.notify("progress", 8, "게임 데이터 변환 시작")
            staging = work / "data.twilight"
            self.step([PYTHON, "-X", "utf8", "-I", BACKEND / "Tools/3ds/data_twilight.py",
                       "--iso", iso, "--output", staging, "--work", work / "cache",
                       "--tools", BACKEND / "programs", "--jobs", str(max(1, min(jobs, 8))),
                       "--any-contents", "--progress-json"], json_progress=True)
            if not staging.is_file() or staging.stat().st_size < 1024 * 1024:
                raise RuntimeError("검증된 출력 파일이 생성되지 않았습니다.")
            if self.cancelled.is_set():
                raise Cancelled()
            # Same filesystem, no replacement on Windows. An interrupted run
            # never exposes the final filename before the backend verifies it.
            os.rename(staging, output)
        self.notify("progress", 100, "완료")
        return output


def cli(args):
    def notify(kind, percent, message):
        print(f"{percent}% {message}" if kind == "progress" else message, flush=True)
    engine = Converter(notify)
    try:
        out = engine.run(args.input, args.output_dir or Path(args.input).parent,
                         args.jobs, args.inspect_only)
    except KeyboardInterrupt:
        engine.cancel()
        return 130
    except Cancelled:
        print("??? ???????.", file=sys.stderr, flush=True)
        return 130
    except Exception as error:
        print(f"ERROR: {error}", file=sys.stderr, flush=True)
        return 1
    if out:
        print(f"COMPLETE: {out}", flush=True)
    return 0


def gui():
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    root = tk.Tk()
    root.title("황혼의 공주 3D · 한글판 변환기")
    root.geometry("660x470")
    root.minsize(620, 430)
    style = ttk.Style(root)
    style.theme_use("clam")
    style.configure("TButton", padding=8)
    root.option_add("*Font", ("맑은 고딕", 10))
    frm = ttk.Frame(root, padding=20)
    frm.pack(fill="both", expand=True)
    frm.columnconfigure(0, weight=1)
    ttk.Label(frm, text="황혼의 공주 3D", font=("맑은 고딕", 21, "bold")).grid(row=0,column=0,columnspan=2,sticky="w")
    ttk.Label(frm, text="한글판 PC 변환기  |  Windows x64  |  인터넷 연결 불필요").grid(row=1,column=0,columnspan=2,sticky="w",pady=(0,14))
    src = tk.StringVar(); dest = tk.StringVar(); status = tk.StringVar(value="일본판 GZ2J01 리비전 0 기반 한글패치판을 선택하세요.")
    ttk.Label(frm,text="게임 파일 (ISO / RVZ)").grid(row=2,column=0,sticky="w")
    ttk.Entry(frm,textvariable=src).grid(row=3,column=0,sticky="ew",pady=(3,10))
    def choose_source():
        name=filedialog.askopenfilename(filetypes=[("GameCube 이미지","*.iso *.rvz"),("모든 파일","*.*")])
        if name:
            src.set(name); dest.set(str(Path(name).parent))
    choose=ttk.Button(frm,text="파일 선택",command=choose_source)
    choose.grid(row=3,column=1,padx=(8,0),pady=(3,10))
    ttk.Label(frm,text="저장 폴더 (최소 10GB 여유 공간)").grid(row=4,column=0,sticky="w")
    ttk.Entry(frm,textvariable=dest).grid(row=5,column=0,sticky="ew",pady=(3,10))
    choose_dest=ttk.Button(frm,text="폴더 선택",command=lambda: dest.set(filedialog.askdirectory() or dest.get()))
    choose_dest.grid(row=5,column=1,padx=(8,0),pady=(3,10))
    bar=ttk.Progressbar(frm,maximum=100);bar.grid(row=6,column=0,columnspan=2,sticky="ew",pady=(9,4))
    ttk.Label(frm,textvariable=status,wraplength=595).grid(row=7,column=0,columnspan=2,sticky="w")
    logs=tk.Text(frm,height=6,wrap="word",state="disabled",font=("Consolas",9))
    logs.grid(row=8,column=0,columnspan=2,sticky="nsew",pady=8);frm.rowconfigure(8,weight=1)
    messages=queue.Queue(); engine=None
    def add_log(text):
        logs.configure(state="normal"); logs.insert("end",text+"\n");logs.see("end");logs.configure(state="disabled")
    def run_thread(source, output):
        try:
            result=engine.run(source,output)
            messages.put(("done",100,str(result)))
        except Cancelled:
            messages.put(("cancelled",0,"변환이 취소되었습니다."))
        except Exception as e:
            messages.put(("error",0,str(e)))
    def start():
        nonlocal engine
        if not src.get() or not dest.get():
            messagebox.showwarning("파일 선택", "게임 파일과 저장 폴더를 먼저 선택하세요.")
            return
        bar["value"]=0;status.set("준비 중")
        start_btn.configure(state="disabled");choose.configure(state="disabled");choose_dest.configure(state="disabled");cancel_btn.configure(state="normal")
        engine=Converter(lambda *m: messages.put(m))
        threading.Thread(target=run_thread,args=(src.get(),dest.get()),daemon=True).start()
    def cancel():
        if engine:
            status.set("변환 취소 중…")
            cancel_btn.configure(state="disabled")
            threading.Thread(target=engine.cancel,daemon=True).start()
    start_btn=ttk.Button(frm,text="변환 시작",command=start)
    start_btn.grid(row=9,column=0,sticky="ew",pady=4)
    cancel_btn=ttk.Button(frm,text="취소",command=cancel,state="disabled")
    cancel_btn.grid(row=9,column=1,padx=(8,0))
    def pump():
        nonlocal engine
        try:
            while True:
                kind,n,text=messages.get_nowait()
                if kind=="progress":
                    bar["value"]=n
                    labels={"Reading the disc":"게임 파일 읽는 중","Preparing the conversion":"변환 준비 중","Converting the models":"모델 변환 중","Checking the models":"모델 검증 중","Preparing distant models":"원거리 모델 준비 중","Preparing the models for the console":"기기용 모델 준비 중","Writing and checking data.twilight":"데이터 생성 및 검증 중"}
                    status.set(f"{n}% · {labels.get(text,text)}")
                elif kind=="log":
                    add_log(text)
                else:
                    engine=None;start_btn.configure(state="normal");choose.configure(state="normal");choose_dest.configure(state="normal");cancel_btn.configure(state="disabled")
                    if kind=="done":
                        bar["value"]=100;status.set("완료! SD카드의 3ds/zeldatp 폴더에 data.twilight를 복사하세요.")
                        messagebox.showinfo("변환 완료",text)
                    else:
                        status.set(text.splitlines()[0]);add_log(text)
                        if kind=="error":messagebox.showerror("변환 실패",text)
        except queue.Empty:
            pass
        root.after(100,pump)
    def close():
        if engine:
            if messagebox.askyesno("변환 중","변환을 취소하시겠습니까?"):
                cancel()
            return
        root.destroy()
    root.protocol("WM_DELETE_WINDOW",close);root.after(100,pump);root.mainloop()


if __name__ == "__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--input",type=Path)
    parser.add_argument("--output-dir",type=Path)
    parser.add_argument("--jobs",type=int,default=4)
    parser.add_argument("--inspect-only",action="store_true")
    args=parser.parse_args()
    sys.exit(cli(args) if args.input else gui())
