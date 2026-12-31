#!/usr/bin/env python3
"""Systematic SECDED, persistent-fault and power-cut sweeps against the compiled C engine."""
import argparse,ctypes,json,os,subprocess,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
MODE=2; HEALTHY=0; SUSPECT=1; DEAD=2; RECOVERY_PENDING=-12

def load():
    build=subprocess.run([sys.executable,str(ROOT/"experiments"/"build_library.py")],cwd=ROOT,capture_output=True,text=True)
    if build.returncode: raise RuntimeError(build.stdout+"\n"+build.stderr)
    lib=ctypes.CDLL(str(ROOT/"c_core"/("libaegismem.dll" if os.name=="nt" else "libaegismem.so")))
    lib.aegis_ffi_init.argtypes=[ctypes.c_int,ctypes.c_uint32]; lib.aegis_ffi_init.restype=ctypes.c_int
    lib.aegis_ffi_inject_transient.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint64,ctypes.c_uint8]; lib.aegis_ffi_inject_transient.restype=ctypes.c_int
    lib.aegis_ffi_inject_stuck.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint64,ctypes.c_uint64]; lib.aegis_ffi_inject_stuck.restype=ctypes.c_int
    lib.aegis_ffi_arm_power_cut.argtypes=[ctypes.c_int32]
    for name in ["aegis_ffi_tick","aegis_ffi_cold_boot"]: getattr(lib,name).restype=ctypes.c_int
    for name in ["aegis_ffi_get_task_active_block","aegis_ffi_get_block_state"]:
        getattr(lib,name).argtypes=[ctypes.c_uint8]; getattr(lib,name).restype=ctypes.c_uint8
    lib.aegis_ffi_verify_task_block.argtypes=[ctypes.c_uint8,ctypes.c_uint8]; lib.aegis_ffi_verify_task_block.restype=ctypes.c_int
    lib.aegis_ffi_verify_task_data.argtypes=[ctypes.c_uint8]; lib.aegis_ffi_verify_task_data.restype=ctypes.c_int
    lib.aegis_ffi_get_task_reference_word.argtypes=[ctypes.c_uint8,ctypes.c_uint8]; lib.aegis_ffi_get_task_reference_word.restype=ctypes.c_uint64
    lib.aegis_ffi_is_telemetry_alive.restype=ctypes.c_int
    return lib

def need(ok,message):
    if not ok: raise AssertionError(message)

def two_set_bit_mask(lib,task_id=0):
    for word in range(32):
        value=lib.aegis_ffi_get_task_reference_word(task_id,word)
        first=value & -value
        remaining=value & (value-1)
        second=remaining & -remaining
        if first and second: return word,first|second
    raise AssertionError("reference image has no word with two set bits")

def verify_recovery(lib,source,expected_source_state,rc,label):
    destination=lib.aegis_ffi_get_task_active_block(0)
    ok=(rc==RECOVERY_PENDING and destination!=source and
        lib.aegis_ffi_get_block_state(source)==expected_source_state and
        lib.aegis_ffi_verify_task_block(0,destination)==1 and
        lib.aegis_ffi_is_telemetry_alive()==1)
    need(ok,f"{label}: rc={rc}, source={source}, destination={destination}, source_state={lib.aegis_ffi_get_block_state(source)}")
    return destination

def run_campaign():
    lib=load()
    # One-shot single-bit upsets are corrected by SECDED and remain on the
    # active block. They must not consume a spare after a single observation.
    single={"cases":0,"passed":0,"failed":0}
    for word in range(32):
        for bit in range(72):
            need(lib.aegis_ffi_init(MODE,100000)==0,"single-bit factory init failed")
            source=lib.aegis_ffi_get_task_active_block(0)
            data_mask=(1<<bit) if bit<64 else 0
            ecc_mask=(1<<(bit-64)) if bit>=64 else 0
            need(lib.aegis_ffi_inject_transient(source,word,data_mask,ecc_mask)==0,"single-bit injection failed")
            rc=lib.aegis_ffi_tick()
            destination=lib.aegis_ffi_get_task_active_block(0)
            ok=(rc==0 and destination==source and
                lib.aegis_ffi_get_block_state(source)==HEALTHY and
                lib.aegis_ffi_verify_task_data(0)==1 and
                lib.aegis_ffi_is_telemetry_alive()==1)
            need(ok,f"single-bit word={word} bit={bit}: rc={rc}, source={source}, destination={destination}, source_state={lib.aegis_ffi_get_block_state(source)}")
            single["cases"]+=1; single["passed"]+=1

    # Exhaustive pairwise SECDED coverage: C(72,2)=2,556 two-bit patterns in one word.
    double={"cases":0,"passed":0,"failed":0}
    for first in range(72):
        for second in range(first+1,72):
            need(lib.aegis_ffi_init(MODE,100000)==0,"double-bit factory init failed")
            source=lib.aegis_ffi_get_task_active_block(0)
            data_mask=(1<<first if first<64 else 0)|(1<<second if second<64 else 0)
            ecc_mask=(1<<(first-64) if first>=64 else 0)|(1<<(second-64) if second>=64 else 0)
            need(lib.aegis_ffi_inject_transient(source,0,data_mask,ecc_mask)==0,"double-bit injection failed")
            rc=lib.aegis_ffi_tick()
            verify_recovery(lib,source,DEAD,rc,f"double-bit positions={first},{second}")
            double["cases"]+=1; double["passed"]+=1

    # A persistent stuck bit is ECC-correctable but is quarantined only after
    # three consecutive health observations; then it must relocate to a spare.
    persistent_single={"cases":0,"passed":0,"failed":0}
    for bit in range(64):
        need(lib.aegis_ffi_init(MODE,100000)==0,"single stuck-at factory init failed")
        source=lib.aegis_ffi_get_task_active_block(0)
        reference=lib.aegis_ffi_get_task_reference_word(0,0)
        mask=1<<bit
        stuck0=mask if reference&mask else 0
        stuck1=0 if reference&mask else mask
        need(lib.aegis_ffi_inject_stuck(source,0,stuck0,stuck1)==0,"single stuck-at injection failed")
        rc=lib.aegis_ffi_tick()
        need(rc==0,f"persistent single stuck-at bit={bit}: first observation rc={rc}")
        rc=lib.aegis_ffi_tick()
        need(rc==0,f"persistent single stuck-at bit={bit}: second observation rc={rc}")
        rc=lib.aegis_ffi_tick()
        verify_recovery(lib,source,SUSPECT,rc,f"persistent single stuck-at bit={bit}")
        persistent_single["cases"]+=1; persistent_single["passed"]+=1

    # Two persistent stuck cells in one word are uncorrectable and must be isolated DEAD.
    need(lib.aegis_ffi_init(MODE,100000)==0,"persistent double stuck-at init failed")
    source=lib.aegis_ffi_get_task_active_block(0)
    word,mask=two_set_bit_mask(lib)
    reference=lib.aegis_ffi_get_task_reference_word(0,word)
    stuck0=mask&reference
    stuck1=mask&(~reference&0xFFFFFFFFFFFFFFFF)
    need(lib.aegis_ffi_inject_stuck(source,word,stuck0,stuck1)==0,"persistent double stuck-at injection failed")
    rc=lib.aegis_ffi_tick()
    verify_recovery(lib,source,DEAD,rc,"persistent double stuck-at")

    # Sweep all 15 mutation cut points spanning quarantine, journal intent, erase/program and map switch.
    cuts=[]
    for cut_after in range(1,16):
        need(lib.aegis_ffi_init(MODE,100000)==0,"power-cut factory init failed")
        source=lib.aegis_ffi_get_task_active_block(0)
        word,mask=two_set_bit_mask(lib)
        reference=lib.aegis_ffi_get_task_reference_word(0,word)
        stuck0=mask&reference
        stuck1=mask&(~reference&0xFFFFFFFFFFFFFFFF)
        need(lib.aegis_ffi_inject_stuck(source,word,stuck0,stuck1)==0,"power-cut persistent fault injection failed")
        lib.aegis_ffi_arm_power_cut(cut_after)
        first=lib.aegis_ffi_tick()
        boot=lib.aegis_ffi_cold_boot()
        post_boot=lib.aegis_ffi_tick()
        destination=lib.aegis_ffi_get_task_active_block(0)
        ok=(lib.aegis_ffi_is_telemetry_alive()==1 and destination!=source and
            lib.aegis_ffi_verify_task_block(0,destination)==1)
        need(ok,f"power cut mutation={cut_after}: first={first}, boot={boot}, tick={post_boot}, destination={destination}")
        cuts.append({"cut_after_mutation":cut_after,"first_tick_status":first,
                     "cold_boot_status":boot,"post_boot_tick_status":post_boot,"verified":True})

    return {
        "evidence_class":"host-compiled C engine FFI simulation; not physical hardware",
        "single_bit_secded":single,
        "pairwise_double_bit_secded":double,
        "persistent_single_bit_stuck_at":persistent_single,
        "persistent_double_bit_stuck_at":{"cases":1,"passed":1},
        "power_cut_boundaries":cuts,
        "result":"PASS"
    }

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=Path)
    args=parser.parse_args()
    result=run_campaign()
    rendered=json.dumps(result,indent=2,sort_keys=True)+"\n"
    if args.out:
        args.out.parent.mkdir(parents=True,exist_ok=True)
        args.out.write_text(rendered,encoding="utf-8")
    print(rendered,end="")
    return 0

if __name__=="__main__":
    raise SystemExit(main())
