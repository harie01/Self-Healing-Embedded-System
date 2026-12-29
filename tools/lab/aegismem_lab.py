#!/usr/bin/env python3
"""Tkinter GUI that drives AegisMem's compiled C99 engine through the existing FFI."""
import ctypes, csv, json, os, subprocess, sys, threading, time
from pathlib import Path
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
ROOT=Path(__file__).resolve().parents[2]
LIB=ROOT/"c_core"/("libaegismem.dll" if os.name=="nt" else "libaegismem.so")
BUILD=ROOT/"experiments"/"build_library.py"
CAMPAIGN=ROOT/"tools"/"engineering"/"run_fault_campaign.py"
STATES={0:"HEALTHY",1:"SUSPECT",2:"DEAD",3:"GOLDEN"}
SYSTEM={0:"NORMAL",1:"FAULT_DETECTED",2:"ISOLATING",3:"RELOCATING",4:"DEGRADED",5:"GOLDEN_CORE_SAFE_MODE",6:"CRASHED",7:"FAIL_CLOSED"}
class Metrics(ctypes.Structure):
    _fields_=[(n,ctypes.c_uint32) for n in ("total_ticks","telemetry_ok_ticks","crash_loops","secded_single_corrections","secded_double_detections","crc_mismatches","transient_repairs","permanent_blocks_isolated","relocations_succeeded","relocations_failed_bad_spare","tasks_shed","golden_core_entries","journal_commits","journal_auto_heals","power_cuts_survived","brick_events")]+[(n,ctypes.c_uint64) for n in ("total_detect_time_us","total_recover_time_us","last_detect_time_us","last_recover_time_us")]+[("detect_events",ctypes.c_uint32),("recover_events",ctypes.c_uint32)]
class Engine:
    def __init__(self):
        subprocess.run([sys.executable,str(BUILD)],cwd=ROOT,check=True)
        self.l=ctypes.CDLL(str(LIB)); L=self.l
        L.aegis_ffi_init.argtypes=[ctypes.c_int,ctypes.c_uint32];L.aegis_ffi_init.restype=ctypes.c_int
        L.aegis_ffi_tick.restype=ctypes.c_int;L.aegis_ffi_cold_boot.restype=ctypes.c_int
        L.aegis_ffi_inject_transient.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint64,ctypes.c_uint8];L.aegis_ffi_inject_transient.restype=ctypes.c_int
        L.aegis_ffi_inject_stuck.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint64,ctypes.c_uint64];L.aegis_ffi_inject_stuck.restype=ctypes.c_int
        L.aegis_ffi_arm_power_cut.argtypes=[ctypes.c_int32]
        L.aegis_ffi_get_sys_state.restype=ctypes.c_int;L.aegis_ffi_get_block_state.argtypes=[ctypes.c_uint8];L.aegis_ffi_get_block_state.restype=ctypes.c_uint8
        L.aegis_ffi_get_task_active_block.argtypes=[ctypes.c_uint8];L.aegis_ffi_get_task_active_block.restype=ctypes.c_uint8
        L.aegis_ffi_get_task_mode.argtypes=[ctypes.c_uint8];L.aegis_ffi_get_task_mode.restype=ctypes.c_uint8
        L.aegis_ffi_get_task_reference_word.argtypes=[ctypes.c_uint8,ctypes.c_uint8];L.aegis_ffi_get_task_reference_word.restype=ctypes.c_uint64
        L.aegis_ffi_get_metrics.argtypes=[ctypes.POINTER(Metrics)];L.aegis_ffi_get_sim_time_us.restype=ctypes.c_uint64;L.aegis_ffi_is_telemetry_alive.restype=ctypes.c_int
        self.reset()
    def reset(self):
        rc=self.l.aegis_ffi_init(2,100000)
        if rc: raise RuntimeError("C engine init failed: "+str(rc))
    def active(self):return int(self.l.aegis_ffi_get_task_active_block(0))
    def stuck_pair(self,b):
        v=int(self.l.aegis_ffi_get_task_reference_word(0,0));m=3
        return self.l.aegis_ffi_inject_stuck(b,0,m&v,m&(~v&0xffffffffffffffff))
    def snapshot(self):
        m=Metrics();self.l.aegis_ffi_get_metrics(ctypes.byref(m))
        blocks=[int(self.l.aegis_ffi_get_block_state(i)) for i in range(16)]
        return {"evidence_class":"host-compiled actual C99 engine / digital storage model; not physical hardware","system_state":int(self.l.aegis_ffi_get_sys_state()),"blocks":[{"id":i,"state":v,"name":STATES.get(v,"UNKNOWN")} for i,v in enumerate(blocks)],"tasks":[{"task":i,"active_block":int(self.l.aegis_ffi_get_task_active_block(i)),"mode":int(self.l.aegis_ffi_get_task_mode(i))} for i in range(4)],"telemetry_alive":bool(self.l.aegis_ffi_is_telemetry_alive()),"simulated_time_us":int(self.l.aegis_ffi_get_sim_time_us()),"metrics":{n:getattr(m,n) for n,_ in m._fields_}}
class App(tk.Tk):
    def __init__(self):
        super().__init__();self.title("AegisMem | Local Engineering Lab");self.geometry("1080x760");self.configure(bg="#101318");self.engine=None;self.campaign=None
        style=ttk.Style(self);style.theme_use("clam");style.configure("TNotebook",background="#101318");style.configure("TNotebook.Tab",background="#27303b",foreground="white",padding=10);style.configure("TFrame",background="#101318");style.configure("TLabel",background="#101318",foreground="#e7edf4")
        h=tk.Frame(self,bg="#171c24",padx=18,pady=14);h.pack(fill="x");tk.Label(h,text="AEGISMEM",bg="#171c24",fg="white",font=("Segoe UI",16,"bold")).pack(side="left");tk.Label(h,text="LOCAL C99 ENGINEERING LAB",bg="#171c24",fg="#9ba9ba").pack(side="left",padx=16);self.status=tk.Label(h,text="BUILDING…",bg="#171c24",fg="#e8c77a");self.status.pack(side="right")
        nb=ttk.Notebook(self);nb.pack(fill="both",expand=True,padx=14,pady=14);live=ttk.Frame(nb,padding=14);bench=ttk.Frame(nb,padding=14);nb.add(live,text="Live fault lab");nb.add(bench,text="Benchmark campaign")
        left=tk.Frame(live,bg="#171c24",padx=14,pady=14);left.pack(side="left",fill="y");tk.Label(left,text="SCENARIOS",bg="#171c24",fg="white",font=("Segoe UI",11,"bold")).pack(anchor="w",pady=(0,10))
        for label,fn in [("Factory reset",self.reset),("Single-bit transient",self.single),("Double-bit transient",self.double),("Persistent stuck-at pair",self.stuck),("Power-cut + cold boot",self.powercut),("Run health tick",self.tick)]:
            tk.Button(left,text=label,command=fn,bg="#293342",fg="white",relief="flat",anchor="w",padx=10,pady=9).pack(fill="x",pady=4)
        tk.Label(left,text="Task 0 active block is selected automatically. Each fault scenario starts from factory state.",bg="#171c24",fg="#aeb9c7",wraplength=230,justify="left").pack(anchor="w",pady=14)
        right=tk.Frame(live,bg="#101318");right.pack(side="left",fill="both",expand=True,padx=(14,0));self.heading=tk.Label(right,text="System state: —",bg="#101318",fg="white",font=("Segoe UI",15,"bold"));self.heading.pack(anchor="w")
        self.grid=tk.Frame(right,bg="#101318");self.grid.pack(fill="x",pady=14);self.cells=[]
        for i in range(16):
            q=tk.Label(self.grid,text=f"{i:02}\n—",width=7,height=3,bg="#27303b",fg="white",font=("Consolas",10,"bold"));q.grid(row=i//8,column=i%8,padx=3,pady=3);self.cells.append(q)
        self.details=tk.Text(right,bg="#171c24",fg="#dce4ee",relief="flat",font=("Consolas",9),height=22,padx=10,pady=8);self.details.pack(fill="both",expand=True)
        top=tk.Frame(bench,bg="#101318");top.pack(fill="x");tk.Label(top,text="4,940-case C-engine fault campaign",bg="#101318",fg="white",font=("Segoe UI",15,"bold")).pack(side="left");tk.Button(top,text="Run full campaign",command=self.run_campaign,bg="#dce4ee",fg="#101318",relief="flat",padx=14,pady=8).pack(side="right")
        tk.Label(bench,text="Runs tools/engineering/run_fault_campaign.py against the compiled C99 engine via ctypes. This is a digital host fault model, not electrical injection or physical HIL.",bg="#101318",fg="#aeb9c7",wraplength=900).pack(anchor="w",pady=12)
        self.out=tk.Text(bench,bg="#171c24",fg="#dce4ee",relief="flat",font=("Consolas",10),padx=12,pady=10);self.out.pack(fill="both",expand=True)
        buttons=tk.Frame(bench,bg="#101318");buttons.pack(fill="x",pady=8);tk.Button(buttons,text="Export JSON",command=self.export_json).pack(side="left");tk.Button(buttons,text="Export CSV",command=self.export_csv).pack(side="left",padx=8)
        self.after(100,self.connect)
    def connect(self):
        try:self.engine=Engine();self.status.config(text="C ENGINE READY",fg="#80d6a1");self.show("Factory initialised")
        except Exception as e:self.status.config(text="BUILD FAILED",fg="#ff8585");messagebox.showerror("Build failed",str(e))
    def show(self,msg):
        s=self.engine.snapshot();self.heading.config(text=f"System: {SYSTEM.get(s['system_state'],'UNKNOWN')}  |  Telemetry: {'ALIVE' if s['telemetry_alive'] else 'DOWN'}")
        colors={0:"#244b38",1:"#715b2a",2:"#67363a",3:"#344d70"}
        for c,b in zip(self.cells,s["blocks"]):c.config(text=f"{b['id']:02}\n{b['name']}",bg=colors.get(b["state"],"#27303b"))
        m=s["metrics"];lines=[f"Digital model time: {s['simulated_time_us']:,} us","", "TASKS"]+[f"Task {t['task']}: active block {t['active_block']:02} / mode {t['mode']}" for t in s["tasks"]]+["","ENGINE METRICS"]+[f"{k}: {v}" for k,v in m.items()]+["",s["evidence_class"]]
        self.details.delete("1.0","end");self.details.insert("end","\n".join(lines));self.log(msg)
    def log(self,msg):self.details.insert("end","\n\n> "+msg);self.details.see("end")
    def reset(self):
        try:self.engine.reset();self.show("Factory reset.")
        except Exception as e:messagebox.showerror("Error",str(e))
    def scenario(self,kind):
        try:
            self.engine.reset();b=self.engine.active()
            if kind=="single":rc=self.engine.l.aegis_ffi_inject_transient(b,0,1,0)
            elif kind=="double":rc=self.engine.l.aegis_ffi_inject_transient(b,0,3,0)
            else:rc=self.engine.stuck_pair(b)
            if rc:raise RuntimeError("Injection returned "+str(rc))
            tick=self.engine.l.aegis_ffi_tick();self.show(f"{kind} fault on source block {b}; tick result {tick}.")
        except Exception as e:messagebox.showerror("Simulation error",str(e))
    def single(self):self.scenario("single")
    def double(self):self.scenario("double")
    def stuck(self):self.scenario("stuck")
    def tick(self):
        try:r=self.engine.l.aegis_ffi_tick();self.show("Health tick returned "+str(r))
        except Exception as e:messagebox.showerror("Error",str(e))
    def powercut(self):
        try:
            self.engine.reset();b=self.engine.active();self.engine.stuck_pair(b);self.engine.l.aegis_ffi_arm_power_cut(3);a=self.engine.l.aegis_ffi_tick();boot=self.engine.l.aegis_ffi_cold_boot();z=self.engine.l.aegis_ffi_tick();self.show(f"Power-cut sequence: tick={a}, cold boot={boot}, resumed tick={z}; source block={b}.")
        except Exception as e:messagebox.showerror("Power-cut model",str(e))
    def run_campaign(self):
        self.out.delete("1.0","end");self.out.insert("end","Running actual C-engine fault campaign…\n");self.status.config(text="CAMPAIGN RUNNING",fg="#e8c77a")
        def work():
            try:
                dest=ROOT/"results"/"local_lab"/"fault_campaign.json";dest.parent.mkdir(parents=True,exist_ok=True)
                p=subprocess.run([sys.executable,str(CAMPAIGN),"--out",str(dest)],cwd=ROOT,capture_output=True,text=True,timeout=900)
                if p.returncode:raise RuntimeError((p.stdout+p.stderr)[-5000:])
                data=json.loads(dest.read_text(encoding="utf-8"));self.campaign=data;self.after(0,lambda:self.done(data))
            except Exception as e:self.after(0,lambda:messagebox.showerror("Campaign failed",str(e)))
        threading.Thread(target=work,daemon=True).start()
    def done(self,d):
        self.status.config(text="CAMPAIGN COMPLETE",fg="#80d6a1");self.out.delete("1.0","end");self.out.insert("end",f"RESULT: {d['result']}\n{d['evidence_class']}\n\n")
        for k,label in [("single_bit_secded","SECDED single-bit"),("pairwise_double_bit_secded","SECDED double-bit"),("persistent_single_bit_stuck_at","Persistent stuck-at")]:
            x=d[k];self.out.insert("end",f"{label:30} {x['passed']}/{x['cases']} passed\n")
        self.out.insert("end",f"Power-cut boundaries verified: {sum(bool(x['verified']) for x in d['power_cut_boundaries'])}/15\n\n"+json.dumps(d,indent=2))
    def export_json(self):
        if not self.campaign:messagebox.showinfo("No data","Run the campaign first.");return
        p=filedialog.asksaveasfilename(defaultextension=".json",filetypes=[("JSON","*.json")])
        if p:Path(p).write_text(json.dumps(self.campaign,indent=2),encoding="utf-8")
    def export_csv(self):
        if not self.campaign:messagebox.showinfo("No data","Run the campaign first.");return
        p=filedialog.asksaveasfilename(defaultextension=".csv",filetypes=[("CSV","*.csv")])
        if p:
            with open(p,"w",newline="",encoding="utf-8") as f:
                w=csv.writer(f);w.writerow(["campaign","cases","passed","failed"])
                for k,label in [("single_bit_secded","SECDED single-bit"),("pairwise_double_bit_secded","SECDED double-bit"),("persistent_single_bit_stuck_at","Persistent stuck-at")]:
                    x=self.campaign[k];w.writerow([label,x["cases"],x["passed"],x["failed"]])
                w.writerow(["Power-cut boundaries",15,sum(bool(x["verified"]) for x in self.campaign["power_cut_boundaries"]),0])
if __name__=="__main__":App().mainloop()
