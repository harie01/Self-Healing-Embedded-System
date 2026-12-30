#!/usr/bin/env python3
"""M4: paired, stratified cross-task permanent-fault topology campaign.

Unlike M3's single-task sequential schedule, M4 distributes permanent stuck-at
faults across all four application tasks using a deterministic per-trial schedule.
The identical (task, word, bit) schedule is replayed against watchdog-only,
dual-bank and AegisMem. Outcomes distinguish verified data, intentional shedding,
explicit fail-closed and silent corruption. Host simulation only.
"""
from __future__ import annotations
import argparse, csv, hashlib, importlib.util, json, os, platform, random
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("m2_harness", ROOT / "experiments" / "run_m2_comparative.py")
M2 = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(M2)
TASKS = 4
SHED, FAILED_CLOSED = 2, 5
SYS_CRASHED = 6
FIELDS = ["faults_k", "mode_id", "architecture", "seed", "faults_scheduled", "faults_applied", "task_schedule", "word_schedule", "bit_schedule", "tick_rcs", "telemetry_alive", "target_tasks", "verified_tasks", "shed_tasks", "fail_closed_tasks", "corrupt_tasks", "silent_corruption", "successful_data_availability", "sys_state", "relocations", "journal_commits", "simulated_elapsed_us"]
SOURCE_FILES = ["c_core/src/aegismem_engine.c", "c_core/src/aegismem_ecc.c", "c_core/src/aegismem_journal.c", "c_core/src/aegismem_cli.c", "c_core/src/aegismem_sim_hal.c", "c_core/include/aegismem_types.h", "c_core/include/aegismem_engine.h", "c_core/include/aegismem_ecc.h", "c_core/include/aegismem_journal.h"]

def sha(path): return hashlib.sha256(Path(path).read_bytes()).hexdigest()
def trial(lib, mode, seed, k):
    rng = random.Random(seed)
    schedule = [(rng.randrange(TASKS), rng.randrange(32), 1 << rng.randrange(64)) for _ in range(k)]
    rc = int(lib.aegis_ffi_init(mode, 100000))
    if rc: raise RuntimeError(f"init failed mode={mode}: {rc}")
    t0 = int(lib.aegis_ffi_get_sim_time_us()); applied = 0; rcs = []
    for task, word, bit in schedule:
        if not bool(lib.aegis_ffi_is_telemetry_alive()): break
        task_mode = int(lib.aegis_ffi_get_task_mode(task))
        if task_mode in (SHED, FAILED_CLOSED): continue
        block = int(lib.aegis_ffi_get_task_active_block(task))
        if block >= 16: continue
        inject_rc = M2.force_stuck_opposite_reference(lib, task, block, word, bit)
        if inject_rc != 0: continue
        applied += 1
        rc = int(lib.aegis_ffi_tick()); rcs.append(rc)
        for _ in range(8):
            if rc != -12: break
            rc = int(lib.aegis_ffi_tick()); rcs.append(rc)
        if rc not in (0, -12): break
    alive = bool(lib.aegis_ffi_is_telemetry_alive())
    targets = sorted({x[0] for x in schedule})
    verified, shed, failed, corrupt = [], [], [], []
    for task in targets:
        state = int(lib.aegis_ffi_get_task_mode(task))
        if state == SHED: shed.append(task); continue
        if state == FAILED_CLOSED: failed.append(task); continue
        block = int(lib.aegis_ffi_get_task_active_block(task))
        valid = bool(lib.aegis_ffi_verify_task_data(task)) if mode == 2 else bool(lib.aegis_ffi_verify_task_block(task, block))
        if valid: verified.append(task)
        else: corrupt.append(task)
    silent = bool(alive and int(lib.aegis_ffi_get_sys_state()) != SYS_CRASHED and corrupt)
    # A safe shed/fail-closed result is explicitly not counted as recovered data.
    data_available = bool(targets) and len(verified) == len(targets)
    m = M2.metrics(lib)
    return {"faults_k":k,"mode_id":mode,"architecture":M2.MODES[mode],"seed":seed,"faults_scheduled":k,"faults_applied":applied,"task_schedule":"|".join(str(x[0]) for x in schedule),"word_schedule":"|".join(str(x[1]) for x in schedule),"bit_schedule":"|".join(f"0x{x[2]:016x}" for x in schedule),"tick_rcs":"|".join(map(str,rcs)),"telemetry_alive":int(alive),"target_tasks":"|".join(map(str,targets)),"verified_tasks":"|".join(map(str,verified)),"shed_tasks":"|".join(map(str,shed)),"fail_closed_tasks":"|".join(map(str,failed)),"corrupt_tasks":"|".join(map(str,corrupt)),"silent_corruption":int(silent),"successful_data_availability":int(data_available),"sys_state":int(lib.aegis_ffi_get_sys_state()),"relocations":int(m.relocations_succeeded),"journal_commits":int(m.journal_commits),"simulated_elapsed_us":int(lib.aegis_ffi_get_sim_time_us())-t0}

def summarize(rows):
    result=[]
    for k in sorted({int(r["faults_k"]) for r in rows}):
        for arch in M2.MODES.values():
            group=[r for r in rows if int(r["faults_k"])==k and r["architecture"]==arch]
            n=len(group)
            result.append({"faults_k":k,"architecture":arch,"trials":n,"mean_faults_applied":round(sum(int(x["faults_applied"]) for x in group)/n,3),"all_scheduled_faults_applied_pct":round(100*sum(int(x["faults_applied"])==k for x in group)/n,2),"all_target_data_available_pct":round(100*sum(int(x["successful_data_availability"]) for x in group)/n,2),"safe_degradation_trials":sum(bool(x["shed_tasks"] or x["fail_closed_tasks"]) for x in group),"silent_corruption":sum(int(x["silent_corruption"]) for x in group),"telemetry_lost_trials":sum(not int(x["telemetry_alive"]) for x in group),"mean_relocations":round(sum(int(x["relocations"]) for x in group)/n,3),"mean_simulated_latency_us":round(sum(int(x["simulated_elapsed_us"]) for x in group)/n,2)})
    return result

def main():
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument("--trials",type=int,default=100); ap.add_argument("--max-faults",type=int,default=8); ap.add_argument("--seed",type=int,default=20261230); ap.add_argument("--out",type=Path,default=ROOT/"results"/"m4_cross_task"); a=ap.parse_args()
    if not 1<=a.trials<=10000 or not 1<=a.max_faults<=16: ap.error("trials must be 1..10000 and max-faults 1..16")
    lib=M2.bind(); out=a.out if a.out.is_absolute() else ROOT/a.out; out.mkdir(parents=True,exist_ok=True); rows=[]
    for k in range(1,a.max_faults+1):
        for i in range(a.trials):
            seed=a.seed+k*100000+i
            for mode in M2.MODES: rows.append(trial(lib,mode,seed,k))
    raw=out/"raw_trials.csv"
    with raw.open("w",newline="",encoding="utf-8") as f:
        w=csv.DictWriter(f,fieldnames=FIELDS); w.writeheader(); w.writerows(rows)
    manifest={"schema_version":1,"campaign_id":"m4-paired-cross-task-fault-topology","evidence_class":"compiled host C-engine simulation; not physical hardware","seed_base":a.seed,"trials_per_k":a.trials,"max_faults":a.max_faults,"total_trials":len(rows),"task_count":TASKS,"task_roles":{"0":"critical telemetry core","1":"critical thermal control","2":"important sensor fusion","3":"optional diagnostics"},"fault_model":"each event is one permanent stuck-opposite-reference bit in a deterministic random task and word; schedule paired across architectures; later events skip a task already safely shed or failed-closed","seed_rule":"seed = base + k*100000 + trial_index; same schedule across architectures","architectures":list(M2.MODES.values()),"library_path":os.path.relpath(M2.LIB,ROOT),"library_sha256":sha(M2.LIB),"source_sha256":{p:sha(ROOT/p) for p in SOURCE_FILES},"harness_sha256":{"m2":sha(ROOT/"experiments"/"run_m2_comparative.py"),"m4":sha(Path(__file__))},"raw_trials_sha256":sha(raw),"python":platform.python_version(),"platform":platform.platform(),"summary":summarize(rows)}
    (out/"summary.json").write_text(json.dumps(manifest,indent=2)+"\n",encoding="utf-8")
    print(json.dumps({"campaign_id":manifest["campaign_id"],"trials":len(rows),"summary":manifest["summary"]},indent=2))
if __name__=="__main__": main()
