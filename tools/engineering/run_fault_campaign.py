#!/usr/bin/env python3
"""Run SECDED, permanent-fault and power-cut injections against the compiled C engine."""
import argparse,ctypes,json,os,subprocess,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]; MODE=2; SUSPECT=1; DEAD=2; RECOVERY_PENDING=-12
def load():
 b=subprocess.run([sys.executable,str(ROOT/"experiments"/"build_library.py")],cwd=ROOT,capture_output=True,text=True)
 if b.returncode: raise RuntimeError(b.stdout+"\n"+b.stderr)
 lib=ctypes.CDLL(str(ROOT/"c_core"/("libaegismem.dll" if os.name=="nt" else "libaegismem.so")))
 lib.aegis_ffi_init.argtypes=[ctypes.c_int,ctypes.c_uint32]; lib.aegis_ffi_init.restype=ctypes.c_int
 lib.aegis_ffi_inject_transient.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint64,ctypes.c_uint8]; lib.aegis_ffi_inject_transient.restype=ctypes.c_int
 lib.aegis_ffi_inject_stuck.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint64,ctypes.c_uint64]; lib.aegis_ffi_inject_stuck.restype=ctypes.c_int
 lib.aegis_ffi_arm_power_cut.argtypes=[ctypes.c_int32]
 for n in ["aegis_ffi_tick","aegis_ffi_cold_boot"]: getattr(lib,n).restype=ctypes.c_int
 for n in ["aegis_ffi_get_task_active_block","aegis_ffi_get_block_state"]: getattr(lib,n).argtypes=[ctypes.c_uint8]; getattr(lib,n).restype=ctypes.c_uint8
 lib.aegis_ffi_verify_task_block.argtypes=[ctypes.c_uint8,ctypes.c_uint8]; lib.aegis_ffi_verify_task_block.restype=ctypes.c_int
 lib.aegis_ffi_get_task_reference_word.argtypes=[ctypes.c_uint8,ctypes.c_uint8]; lib.aegis_ffi_get_task_reference_word.restype=ctypes.c_uint64
 lib.aegis_ffi_is_telemetry_alive.restype=ctypes.c_int
 return lib
def need(ok,msg):
 if not ok: raise AssertionError(msg)
def two_set_bit_mask(lib, task_id=0):
 for word in range(32):
  value=lib.aegis_ffi_get_task_reference_word(task_id,word)
  first=value & -value
  remaining=value & (value-1)
  second=remaining & -remaining
  if first and second: return word, first | second
 raise AssertionError("reference image has no word with two set bits")
def run_campaign():
 l=load(); single={"cases":0,"passed":0,"failed":0}
 for word in range(32):
  for bit in range(72):
   need(l.aegis_ffi_init(MODE,100000)==0,"factory init failed"); src=l.aegis_ffi_get_task_active_block(0)
   dm=(1<<bit) if bit<64 else 0; em=(1<<(bit-64)) if bit>=64 else 0
   need(l.aegis_ffi_inject_transient(src,word,dm,em)==0,"SEU injection failed")
   rc=l.aegis_ffi_tick(); dst=l.aegis_ffi_get_task_active_block(0)
   ok=(rc==RECOVERY_PENDING and dst!=src and l.aegis_ffi_get_block_state(src)==SUSPECT and l.aegis_ffi_verify_task_block(0,dst)==1 and l.aegis_ffi_is_telemetry_alive()==1)
   single["cases"]+=1; single["passed"]+=int(ok); single["failed"]+=int(not ok); need(ok,f"SEU recovery failed word={word} bit={bit} status={rc}")
 need(l.aegis_ffi_init(MODE,100000)==0,"double-bit init failed"); src=l.aegis_ffi_get_task_active_block(0)
 need(l.aegis_ffi_inject_transient(src,0,3,0)==0,"double-bit inject failed"); rc=l.aegis_ffi_tick(); dst=l.aegis_ffi_get_task_active_block(0)
 need(rc==RECOVERY_PENDING and dst!=src and l.aegis_ffi_get_block_state(src)==DEAD and l.aegis_ffi_verify_task_block(0,dst)==1,"double-bit recovery failed")
 need(l.aegis_ffi_init(MODE,100000)==0,"stuck-at init failed"); src=l.aegis_ffi_get_task_active_block(0)
 word,mask=two_set_bit_mask(l); need(l.aegis_ffi_inject_stuck(src,word,mask,0)==0,"stuck-at inject failed"); rc=l.aegis_ffi_tick(); dst=l.aegis_ffi_get_task_active_block(0)
 need(rc==RECOVERY_PENDING and dst!=src and l.aegis_ffi_get_block_state(src)==DEAD and l.aegis_ffi_verify_task_block(0,dst)==1,"stuck-at recovery failed")
 cuts=[]
 for n in range(7,13):
  need(l.aegis_ffi_init(MODE,100000)==0,"power-cut init failed"); src=l.aegis_ffi_get_task_active_block(0)
  word,mask=two_set_bit_mask(l); need(l.aegis_ffi_inject_stuck(src,word,mask,0)==0,"power-cut fault injection failed"); l.aegis_ffi_arm_power_cut(n)
  first=l.aegis_ffi_tick(); boot=l.aegis_ffi_cold_boot(); tick=l.aegis_ffi_tick(); dst=l.aegis_ffi_get_task_active_block(0)
  ok=l.aegis_ffi_is_telemetry_alive()==1 and dst!=src and l.aegis_ffi_verify_task_block(0,dst)==1
  need(ok,f"power cut {n} failed first={first} boot={boot} tick={tick}")
  cuts.append({"cut_after_mutation":n,"first_tick_status":first,"cold_boot_status":boot,"post_boot_tick_status":tick,"verified":True})
 return {"evidence_class":"host-compiled C engine FFI simulation; not physical hardware","single_bit_secded":single,
 "double_bit":{"cases":1,"passed":1},"persistent_stuck_at":{"cases":1,"passed":1},"power_cut_boundaries":cuts,"result":"PASS"}
def main():
 p=argparse.ArgumentParser(description=__doc__); p.add_argument("--out",type=Path); a=p.parse_args(); r=run_campaign(); s=json.dumps(r,indent=2,sort_keys=True)+"\n"
 if a.out: a.out.parent.mkdir(parents=True,exist_ok=True); a.out.write_text(s)
 print(s,end=""); return 0
if __name__=="__main__": raise SystemExit(main())
