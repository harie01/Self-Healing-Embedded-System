#!/usr/bin/env python3
"""Verify M4 paired cross-task campaign completeness, schedule fairness and provenance."""
import argparse, csv, hashlib, importlib.util, json, random
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
RUNNER=ROOT/"experiments"/"run_m4_cross_task.py"
SPEC=importlib.util.spec_from_file_location("m4",RUNNER)
M4=importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M4)
def sha(path): return hashlib.sha256(Path(path).read_bytes()).hexdigest()
def main():
    ap=argparse.ArgumentParser(); ap.add_argument("--dir",type=Path,required=True); args=ap.parse_args()
    folder=args.dir if args.dir.is_absolute() else ROOT/args.dir
    raw=folder/"raw_trials.csv"; summary_path=folder/"summary.json"; errors=[]
    if not raw.is_file() or not summary_path.is_file(): raise SystemExit("[FAIL] raw_trials.csv and summary.json are required")
    manifest=json.loads(summary_path.read_text(encoding="utf-8"))
    if sha(raw)!=manifest.get("raw_trials_sha256"): errors.append("raw CSV hash mismatch")
    for rel,expected in manifest.get("source_sha256",{}).items():
        if not (ROOT/rel).is_file() or sha(ROOT/rel)!=expected: errors.append(f"source hash mismatch: {rel}")
    for key,rel in (("m2","experiments/run_m2_comparative.py"),("m4","experiments/run_m4_cross_task.py")):
        if sha(ROOT/rel)!=manifest.get("harness_sha256",{}).get(key): errors.append(f"harness hash mismatch: {rel}")
    library=ROOT/manifest.get("library_path","")
    if not library.is_file() or sha(library)!=manifest.get("library_sha256"): errors.append("compiled library hash mismatch")
    with raw.open(newline="",encoding="utf-8-sig") as handle: rows=list(csv.DictReader(handle))
    expected=manifest.get("max_faults",0)*manifest.get("trials_per_k",0)*len(M4.M2.MODES)
    if len(rows)!=expected or len(rows)!=manifest.get("total_trials"): errors.append(f"trial count mismatch: {len(rows)} != {expected}")
    paired={}; architecture_sets={}
    for row in rows:
        key=(int(row["faults_k"]),int(row["seed"]))
        signature=(row["task_schedule"],row["word_schedule"],row["bit_schedule"])
        trial_index=int(row["seed"])-int(manifest["seed_base"])-key[0]*100000
        if not 0<=trial_index<int(manifest["trials_per_k"]): errors.append(f"seed outside declared trial range: {key}"); break
        rng=random.Random(int(row["seed"]))
        expected_schedule=[(rng.randrange(M4.TASKS),rng.randrange(32),1<<rng.randrange(64)) for _ in range(key[0])]
        actual_schedule=list(zip([int(x) for x in row["task_schedule"].split("|")],[int(x) for x in row["word_schedule"].split("|")],[int(x,16) for x in row["bit_schedule"].split("|")]))
        if actual_schedule!=expected_schedule: errors.append(f"seed schedule does not reproduce: {key}"); break
        if key in paired and paired[key]!=signature: errors.append(f"unpaired schedule: {key}"); break
        paired[key]=signature
        architecture_sets.setdefault(key,set()).add(row["architecture"])
        if int(row["faults_scheduled"])!=int(row["faults_k"]): errors.append(f"scheduled count mismatch: {key}"); break
        if int(row["faults_applied"])>int(row["faults_scheduled"]): errors.append(f"faults applied exceeds schedule: {key}"); break
        if row["architecture"]=="aegismem" and int(row["faults_applied"])!=int(row["faults_k"]): errors.append(f"AegisMem incomplete schedule: {key}"); break
        if row["architecture"]=="aegismem" and int(row["silent_corruption"]): errors.append(f"AegisMem silent corruption: {key}"); break
    expected_arch=set(M4.M2.MODES.values())
    if any(value!=expected_arch for value in architecture_sets.values()): errors.append("missing architecture in one or more paired trials")
    numeric={"faults_k","mode_id","seed","faults_scheduled","faults_applied","telemetry_alive","silent_corruption","successful_data_availability","sys_state","relocations","journal_commits","simulated_elapsed_us"}
    normalized=[{key:(int(value) if key in numeric else value) for key,value in row.items()} for row in rows]
    if M4.summarize(normalized)!=manifest.get("summary"): errors.append("summary metrics do not match raw CSV")
    if errors:
        print("\n".join("[FAIL] "+item for item in errors)); return 1
    print(f"[PASS] M4 {len(rows)} trials; paired schedules, architecture coverage, full AegisMem injection, source/library/harness hashes and summary verified")
    return 0
if __name__=="__main__": raise SystemExit(main())
