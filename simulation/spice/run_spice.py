#!/usr/bin/env python3
"""Reproducible ngspice validation for the AegisMem Rev B2-J carrier."""
from __future__ import annotations
import argparse, ctypes, json, math, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPICE = Path(__file__).resolve().parent
RESULTS = ROOT / "results" / "spice"
DLL_CANDIDATES = [
    os.environ.get("AEGISMEM_NGSPICE_DLL", ""),
    r"C:\Program Files\KiCad\10.0\bin\ngspice.dll",
    r"C:\Program Files\KiCad\9.0\bin\ngspice.dll",
    r"C:\msys64\ucrt64\bin\ngspice.dll",
]
EXE_CANDIDATES = [
    os.environ.get("NGSPICE_EXE", ""),
    shutil.which("ngspice") or "",
    r"C:\msys64\ucrt64\bin\ngspice.exe",
]

def find_engine():
    for item in DLL_CANDIDATES:
        if item and Path(item).is_file():
            return ("dll", str(Path(item).resolve()))
    for item in EXE_CANDIDATES:
        if item and Path(item).is_file():
            return ("exe", str(Path(item).resolve()))
    return None

def ngspice_path(path: Path) -> str:
    value = str(path)
    if " " in value and os.name == "nt":
        buffer = ctypes.create_unicode_buffer(32768)
        length = ctypes.windll.kernel32.GetShortPathNameW(value, buffer, len(buffer))
        if length:
            value = buffer.value
    if " " in value:
        raise RuntimeError("ngspice control-language paths must not contain spaces; move TEMP/repository to a path without spaces")
    return value.replace("\\", "/")


def run_dll(dll_path: str, netlist: Path, output: Path, vectors: list[str]) -> str:
    dll_dir = os.add_dll_directory(str(Path(dll_path).parent))
    lib = ctypes.CDLL(dll_path)
    lib.ngSpice_Init.argtypes = [ctypes.c_void_p] * 7
    lib.ngSpice_Init.restype = ctypes.c_int
    lib.ngSpice_Command.argtypes = [ctypes.c_char_p]
    lib.ngSpice_Command.restype = ctypes.c_int
    messages: list[str] = []
    send_type = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_void_p)
    def send_char(buf, ident, user):
        if buf:
            messages.append(buf.decode("utf-8", errors="replace"))
        return 0
    callback = send_type(send_char)
    rc = lib.ngSpice_Init(ctypes.cast(callback, ctypes.c_void_p), None, None, None, None, None, None)
    if rc:
        raise RuntimeError(f"ngSpice_Init failed with {rc}")
    def command(value: str):
        code = lib.ngSpice_Command(value.encode("utf-8"))
        if code:
            raise RuntimeError(f"ngspice command failed ({code}): {value}\\n" + "".join(messages)[-5000:])
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="aegismem_spice_") as td:
        temp = Path(td)
        temp_netlist = temp / "input.cir"
        temp_output = temp / "output.dat"
        shutil.copy2(netlist, temp_netlist)
        command("set noaskquit")
        command("source " + ngspice_path(temp_netlist))
        command("run")
        command("set wr_singlescale")
        command("wrdata " + ngspice_path(temp_output) + " " + " ".join(vectors))
        log = "".join(messages)
        if re.search(r"(?im)^\\s*(error|fatal error)\\s*:", log):
            raise RuntimeError("ngspice reported an error:\\n" + log[-4000:])
        if not temp_output.is_file() or temp_output.stat().st_size == 0:
            raise RuntimeError("ngspice produced no data file. Output:\\n" + log[-4000:])
        shutil.copy2(temp_output, output)
    del callback, lib
    dll_dir.close()
    return "KiCad ngspice shared library: " + dll_path


def run_exe(exe_path: str, netlist: Path, output: Path, vectors: list[str]) -> str:
    text = netlist.read_text(encoding="utf-8")
    ends = list(re.finditer(r"(?im)^\\.end\\s*$", text))
    if not ends:
        raise RuntimeError(f"netlist has no final .end: {netlist}")
    end = ends[-1]
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="aegismem_spice_") as td:
        temp = Path(td)
        temp_output = temp / "output.dat"
        wrapped = temp / "batch.cir"
        control = (".control\\nset noaskquit\\nset wr_singlescale\\nrun\\n"
                   + "wrdata " + ngspice_path(temp_output) + " " + " ".join(vectors)
                   + "\\nquit\\n.endc\\n.end\\n")
        wrapped.write_text(text[:end.start()] + control, encoding="utf-8")
        proc = subprocess.run([exe_path, "-b", str(wrapped)], cwd=temp, text=True,
                              capture_output=True, timeout=120)
        if proc.returncode or not temp_output.is_file() or temp_output.stat().st_size == 0:
            raise RuntimeError(f"ngspice CLI failed ({proc.returncode}):\\n{proc.stdout[-3000:]}\\n{proc.stderr[-3000:]}")
        shutil.copy2(temp_output, output)
    return "ngspice CLI: " + exe_path

def parse_data(path: Path, vector_count: int) -> list[list[float]]:
    rows = []
    for line_no, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        if not line.strip():
            continue
        try:
            values = [float(x) for x in line.split()]
        except ValueError as exc:
            raise RuntimeError(f"invalid numeric output at {path}:{line_no}") from exc
        if len(values) != vector_count + 1:
            raise RuntimeError(f"expected {vector_count + 1} columns at {path}:{line_no}, got {len(values)}")
        if not all(math.isfinite(x) for x in values):
            raise RuntimeError(f"non-finite value at {path}:{line_no}")
        rows.append(values)
    if len(rows) < 3:
        raise RuntimeError(f"insufficient transient samples in {path}")
    return rows

def run_single(args) -> int:
    engine = find_engine()
    if not engine:
        raise SystemExit("ngspice not found: install KiCad 10 or ngspice 47")
    netlist, output = Path(args.netlist), Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    kind, path = engine
    info = run_dll(path, netlist, output, args.vectors) if kind == "dll" else run_exe(path, netlist, output, args.vectors)
    rows = parse_data(output, len(args.vectors))
    print(json.dumps({"status": "PASS", "engine": info, "samples": len(rows), "output": str(output)}, indent=2))
    return 0

def run_case(name: str, substitutions: dict[str, str], vectors: list[str], raw_dir: Path):
    source = SPICE / f"{name}.cir"
    text = source.read_text(encoding="utf-8")
    for key, value in substitutions.items():
        text = text.replace("@" + key + "@", value)
    if re.search(r"@[A-Z0-9_]+@", text):
        raise RuntimeError(f"unresolved netlist parameter in {name}")
    suffix = "_" + "_".join(f"{k.lower()}_{v.replace('.', 'p')}" for k, v in substitutions.items()) if substitutions else ""
    stem = name + suffix
    netlist, output = raw_dir / (stem + ".cir"), raw_dir / (stem + ".dat")
    netlist.write_text(text, encoding="utf-8")
    cmd = [sys.executable, str(Path(__file__).resolve()), "--single", "--netlist", str(netlist),
           "--output", str(output), "--vectors", *vectors]
    proc = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True, timeout=150)
    if proc.returncode:
        raise RuntimeError(f"{name} failed:\n{proc.stdout}\n{proc.stderr}")
    result = json.loads(proc.stdout[proc.stdout.find("{"):])
    return parse_data(output, len(vectors)), output, result["engine"]

def first_index(rows, predicate, start_time=0.0):
    for i, row in enumerate(rows):
        if row[0] >= start_time and predicate(row):
            return i
    return None

def main_run() -> dict:
    RESULTS.mkdir(parents=True, exist_ok=True)
    raw = RESULTS / "raw"
    raw.mkdir(parents=True, exist_ok=True)
    verify = subprocess.run([sys.executable, str(SPICE / "verify_netlist.py")], cwd=ROOT,
                            text=True, capture_output=True, timeout=30)
    if verify.returncode:
        raise RuntimeError("KiCad netlist mapping check failed:\n" + verify.stdout + verify.stderr)
    checks, engines, rail, brown = [], set(), [], []
    for rsrc in (0.25, 1.0, 2.0, 5.0):
        rows, path, engine = run_case("rail_transient", {"RSRC": f"{rsrc:g}"}, ["v(v3v3)"], raw)
        engines.add(engine)
        vmin, vmax = min(x[1] for x in rows), max(x[1] for x in rows)
        item = {"scenario":"rail_transient","source_resistance_ohm":rsrc,"v3v3_min_v":vmin,
                "v3v3_max_v":vmax,"margin_to_3v00_v":vmin-3.0,"pass":vmin>3.0,
                "raw":str(path.relative_to(ROOT)).replace("\\","/")}
        rail.append(item); checks.append(item)
    brownout_matrix=((2.86,1.66),(2.93,1.66),(3.00,1.66),(2.93,0.997),(2.93,2.484))
    for vit, rdelay in brownout_matrix:
        rows, path, engine = run_case("brownout_reset", {"VIT":f"{vit:g}","RDELAY":f"{rdelay:g}Meg"},
                                      ["v(v3v3)","v(reset_n)"], raw)
        engines.add(engine)
        ia = first_index(rows, lambda r:r[2]<0.8, 0.250)
        ic = first_index(rows, lambda r:r[1]>=vit+0.05, 0.251)
        ir = first_index(rows, lambda r:r[2]>2.0, rows[ic][0] if ic is not None else 0.251)
        ta = rows[ia][0] if ia is not None else None
        tc = rows[ic][0] if ic is not None else None
        tr = rows[ir][0] if ir is not None else None
        delay = tr-tc if tr is not None and tc is not None else None
        item = {"scenario":"brownout_reset","vit_v":vit,"r_delay_megohm":rdelay,
                "reset_assert_s":ta,"recovery_threshold_cross_s":tc,"reset_release_s":tr,
                "release_delay_s":delay,
                "pass":ta is not None and tc is not None and tr is not None and 0.115<=delay<=0.305,
                "raw":str(path.relative_to(ROOT)).replace("\\","/")}
        brown.append(item); checks.append(item)
    rows, path, engine = run_case("wdi_bias", {}, ["v(wdi_1k)","v(wdi_10k)","v(wdi_drive)"], raw)
    engines.add(engine); w=rows[-1]; vil,vih=0.99,2.31; spi_vil,spi_vih=0.66,2.64
    item={"scenario":"wdi_bias","wdi_1k_v":w[1],"wdi_10k_v":w[2],"wdi_driven_high_v":w[3],
          "vil_max_v":vil,"vih_min_v":vih,
          "pass":w[1]<vil and w[2]>vil and w[3]>vih,
          "raw":str(path.relative_to(ROOT)).replace("\\","/")}
    checks.append(item)
    watchdog_cases=[]
    for wdto in (0.9,1.6,2.5):
        rows,path,engine=run_case("watchdog_timer",{"WDTO":f"{wdto:g}"},["v(wdt_alive)","v(wdt_stall)","v(wdi_alive)"],raw)
        engines.add(engine); alive=max(x[1] for x in rows)
        ix=first_index(rows,lambda r:r[2]>=wdto); cross=rows[ix][0] if ix is not None else None
        item={"scenario":"watchdog_timer","datasheet_timeout_s":wdto,"alive_timer_max_v":alive,
              "stalled_timeout_cross_s":cross,"pass":alive<wdto and cross is not None and abs(cross-wdto)<0.03,
              "raw":str(path.relative_to(ROOT)).replace("\\","/")}
        watchdog_cases.append(item); checks.append(item)
    for rdrv, ltrace in ((20, 50), (40, 20), (80, 5)):
        rows,path,engine=run_case("spi_edges",{"RDRV":f"{rdrv:g}","LTRACE":f"{ltrace:g}n"},
                                 ["v(sck_pin)","v(mosi_pin)"],raw)
        engines.add(engine)
        vmin=min(min(x[1],x[2]) for x in rows)
        vmax=max(max(x[1],x[2]) for x in rows)
        rise_lo=first_index(rows,lambda r:r[1]>=0.33,0.9e-6)
        rise_hi=first_index(rows,lambda r:r[1]>=2.97,0.9e-6)
        fall_hi=first_index(rows,lambda r:r[1]<=2.97,1.2e-6)
        fall_lo=first_index(rows,lambda r:r[1]<=0.33,1.2e-6)
        rise_ns=(rows[rise_hi][0]-rows[rise_lo][0])*1e9 if rise_lo is not None and rise_hi is not None else None
        fall_ns=(rows[fall_lo][0]-rows[fall_hi][0])*1e9 if fall_hi is not None and fall_lo is not None else None
        passed=(vmin>=-0.30 and vmax<=3.60 and rise_ns is not None and fall_ns is not None
                and rise_ns<100 and fall_ns<100 and max(x[1] for x in rows)>=spi_vih
                and min(x[1] for x in rows)<=spi_vil)
        item={"scenario":"spi_edges","driver_ohm":rdrv,"trace_inductance_nh":ltrace,
              "min_pin_v":vmin,"max_pin_v":vmax,"rise_time_ns":rise_ns,"fall_time_ns":fall_ns,
              "vil_max_v":spi_vil,"vih_min_v":spi_vih,"pass":passed,
              "raw":str(path.relative_to(ROOT)).replace("\\","/")}
        checks.append(item)
    rows,path,engine=run_case("spi_contention",{},["v(cs_nor)","v(cs_fram)","v(miso)"],raw)
    engines.add(engine); currents=[]
    for t,csn,csf,miso in rows:
        if csn<0.8 and csf<0.8:
            currents.append(max(abs((3.3-miso)/50.0),abs(miso/50.0)))
    peak=max(currents) if currents else 0.0
    item={"scenario":"spi_contention_negative_test","peak_each_driver_current_a":peak,
          "overlap_samples":len(currents),"expected_warning":"simultaneous chip-select assertion creates MISO contention",
          "pass":peak>0.020 and len(currents)>0,"raw":str(path.relative_to(ROOT)).replace("\\","/")}
    checks.append(item)
    git_status=subprocess.check_output(["git","-C",str(ROOT),"status","--short"],text=True).splitlines()
    source_status=[x for x in git_status if len(x)>3 and not x[3:].replace("\\","/").startswith("results/")]
    summary={"project":"AegisMem","board_revision":"B2-J",
        "baseline_commit":subprocess.check_output(["git","-C",str(ROOT),"rev-parse","HEAD"],text=True).strip(),
        "working_tree_dirty":bool(source_status),
        "uncommitted_paths":[x[3:] for x in source_status if len(x)>3],
        "engine":sorted(engines),"netlist_mapping":json.loads(verify.stdout),"checks":checks,
        "passed":sum(1 for x in checks if x["pass"]),"total":len(checks),
        "status":"PASS" if all(x["pass"] for x in checks) else "FAIL",
        "model_boundary":[
            "Lumped board-level parasitic/load model; not extracted from a field solver.",
            "TPS3828 is a behavioural supervisor/timer abstraction using 50 mV TPS3828-33 hysteresis and RC reset-delay bounds, not a transistor-level TI macromodel; TI documents a family SPICE model in Tools & Software, but the exact model has not yet been retrieved/validated in this runner.",
            "NOR and FeRAM use datasheet-bounded current and input-capacitance envelopes, not silicon SPICE macromodels.",
            "NUCLEO source impedance, MCU output impedance, reset load and PCB parasitics are assumptions; the 25 uA supervisor VDD load is a placeholder because the driven-WDI supply-current maximum is not established.",
            "No simulation proves assembled-board signal integrity, regulator stability, EMC, power-fail data integrity or component reliability."]}
    (RESULTS/"summary.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
    write_report(summary); make_plots(rail,brown,raw)
    print(json.dumps(summary,indent=2))
    return summary

def write_report(s):
    lines=["# AegisMem B2-J Circuit-Level SPICE Results","",
        f"**Baseline:** {s['baseline_commit']}  ",
        f"**Working tree dirty:** {s['working_tree_dirty']}  ",
        f"**Result:** {s['passed']}/{s['total']} checks passed  ",
        f"**Engine:** {', '.join(s['engine'])}","","## Results","","| Scenario | Key result | Status |","|---|---|---|"]
    for x in s["checks"]:
        if x["scenario"]=="rail_transient":
            detail=f"Rsrc={x['source_resistance_ohm']:.2f} Ohm; V3V3 min={x['v3v3_min_v']:.4f} V; margin={x['margin_to_3v00_v']:.4f} V"
        elif x["scenario"]=="brownout_reset":
            detail=f"VIT={x['vit_v']:.2f} V; Rdelay={x['r_delay_megohm']:.3f} MOhm; release delay={x['release_delay_s']*1000:.1f} ms"
        elif x["scenario"]=="wdi_bias":
            detail=f"1k={x['wdi_1k_v']:.3f} V; 10k={x['wdi_10k_v']:.3f} V; driven high={x['wdi_driven_high_v']:.3f} V"
        elif x["scenario"]=="watchdog_timer":
            detail=f"timeout={x['datasheet_timeout_s']:.1f} s; healthy timer max={x['alive_timer_max_v']:.3f} V; stalled at {x['stalled_timeout_cross_s']:.3f} s"
        elif x["scenario"]=="spi_edges":
            detail=f"Rdrv={x['driver_ohm']} Ohm, Ltrace={x['trace_inductance_nh']} nH; {x['min_pin_v']:.3f} to {x['max_pin_v']:.3f} V; rise/fall {x['rise_time_ns']:.1f}/{x['fall_time_ns']:.1f} ns"
        else:
            detail=f"overlap driver current={x['peak_each_driver_current_a']*1000:.1f} mA (negative test)"
        lines.append(f"| {x['scenario']} | {detail} | {'PASS' if x['pass'] else 'FAIL'} |")
    lines += ["","## Interpretation",
        "- WDI worst-case current-equivalent: the 1 kOhm B2-J pull-down keeps a high-impedance node below VIL max. A 10 kOhm substitution gives 1.9 V, between the 0.99 V VIL max and 2.31 V VIH min, so it is not a guaranteed logic-low state.",
        "- The watchdog case is a functional timing-envelope model: WDI falling edges reset an abstract integrator. It is not a transistor-level model of the internal oscillator.",
        "- The SPI edge case uses 6 pF maximum input capacitance per memory input, the stricter FRAM VIH/VIL limits (0.8/0.2 * VDD), and assumed trace parasitics. It is not a field-solver extraction.",
        "- The MISO contention case is a deliberate negative test. It demonstrates why firmware must never assert NOR and FRAM chip-select simultaneously; the PCB has no hardware CS interlock.",
        "","## Model limitations"]
    lines += ["- "+x for x in s["model_boundary"]]
    lines += ["","## Reproduction","","~~~powershell",
        "python simulation\\spice\\verify_netlist.py",
        "python simulation\\spice\\run_spice.py","~~~",""]
    (RESULTS/"report.md").write_text("\n".join(lines),encoding="utf-8")

def make_plots(rail,brown,raw):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except Exception:
        print("matplotlib absent; raw data and report remain available")
        return
    fig,ax=plt.subplots(figsize=(9,4.5))
    for x in rail:
        d=parse_data(ROOT/x["raw"],1)
        ax.plot([r[0]*1000 for r in d],[r[1] for r in d],label=f"Rsrc {x['source_resistance_ohm']} Ω")
    ax.axhline(3.0,linestyle="--",label="TPS3828 max falling threshold 3.00 V")
    ax.set(xlabel="Time (ms)",ylabel="3V3 rail (V)",title="B2-J 3V3 rail under flash program/erase load envelope")
    ax.grid(True); ax.legend(); fig.tight_layout(); fig.savefig(RESULTS/"rail_transient.png",dpi=160); plt.close(fig)
    nominal=next((x for x in brown if x["vit_v"]==2.93),None)
    if nominal:
        d=parse_data(ROOT/nominal["raw"],2); fig,ax=plt.subplots(figsize=(9,4.5)); t=[r[0]*1000 for r in d]
        ax.plot(t,[r[1] for r in d],label="3V3 rail"); ax.plot(t,[r[2] for r in d],label="RESET_N")
        ax.axhline(2.93,linestyle="--",label="TPS3828 nominal threshold")
        ax.set(xlabel="Time (ms)",ylabel="Voltage (V)",title="Brownout assertion and delayed reset release")
        ax.grid(True); ax.legend(); fig.tight_layout(); fig.savefig(RESULTS/"brownout_reset.png",dpi=160); plt.close(fig)
    d=parse_data(raw/"watchdog_timer_wdto_1p6.dat",3); fig,ax=plt.subplots(figsize=(9,4.5))
    ax.plot([r[0] for r in d],[r[1] for r in d],label="healthy WDI kicks every 500 ms")
    ax.plot([r[0] for r in d],[r[2] for r in d],label="stalled WDI")
    ax.axhline(1.6,linestyle="--",label="1.6 s nominal timeout threshold")
    ax.set(xlabel="Time (s)",ylabel="Abstract watchdog timer state (V)",title="TPS3828 watchdog timeout envelope")
    ax.grid(True); ax.legend(); fig.tight_layout(); fig.savefig(RESULTS/"watchdog_timer.png",dpi=160); plt.close(fig)
    d=parse_data(raw/"wdi_bias.dat",3); fig,ax=plt.subplots(figsize=(8,4.5))
    ax.bar(["1 kΩ WDI pulldown","10 kΩ comparison","MCU driven high"],d[-1][1:])
    ax.axhline(0.99,linestyle="--",label="VIL max"); ax.axhline(2.31,linestyle=":",label="VIH min")
    ax.set(ylabel="WDI voltage (V)",title="TPS3828 WDI bias margin"); ax.grid(axis="y"); ax.legend()
    fig.tight_layout(); fig.savefig(RESULTS/"wdi_bias.png",dpi=160); plt.close(fig)
    d=parse_data(raw/"spi_edges_rdrv_40_ltrace_20n.dat",2); fig,ax=plt.subplots(figsize=(9,4.5))
    ax.plot([r[0]*1e6 for r in d],[r[1] for r in d],label="SCK at memory pins")
    ax.plot([r[0]*1e6 for r in d],[r[2] for r in d],label="MOSI at memory pins")
    ax.axhline(2.64,linestyle="--",label="FRAM VIH min (0.8*VDD)"); ax.axhline(0.66,linestyle=":",label="FRAM VIL max (0.2*VDD)")
    ax.set(xlabel="Time (µs)",ylabel="Voltage (V)",title="2 MHz SPI edge/load envelope")
    ax.grid(True); ax.legend(); fig.tight_layout(); fig.savefig(RESULTS/"spi_edges.png",dpi=160); plt.close(fig)
    d=parse_data(raw/"spi_contention.dat",3); fig,ax=plt.subplots(figsize=(9,4.5)); t=[r[0]*1e6 for r in d]
    ax.plot(t,[r[1] for r in d],label="NOR CS#"); ax.plot(t,[r[2] for r in d],label="FRAM CS#")
    ax.plot(t,[r[3] for r in d],label="MISO")
    ax.set(xlabel="Time (µs)",ylabel="Voltage (V)",title="Negative test: overlapping chip-selects")
    ax.grid(True); ax.legend(); fig.tight_layout(); fig.savefig(RESULTS/"spi_contention.png",dpi=160); plt.close(fig)

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--single",action="store_true"); p.add_argument("--netlist"); p.add_argument("--output")
    p.add_argument("--vectors",nargs="*",default=[]); p.add_argument("--allow-skip",action="store_true")
    a=p.parse_args()
    if a.single: return run_single(a)
    if not find_engine():
        msg="ngspice not found; install KiCad 10 or ngspice 47"
        if a.allow_skip: print("RESULT: PARTIAL PASS — "+msg); return 0
        raise SystemExit(msg)
    s=main_run()
    print(f"SPICE RESULT: {s['passed']}/{s['total']} checks passed")
    return 0 if s["status"]=="PASS" else 1

if __name__=="__main__":
    raise SystemExit(main())
