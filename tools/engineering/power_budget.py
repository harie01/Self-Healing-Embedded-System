#!/usr/bin/env python3
"""Evidence-gated power estimator. Unknown inputs force INCOMPLETE."""
import argparse,json
from pathlib import Path

def default_manifest():
 return {"profile":"Rev-B2-J reference estimate (not measurement)","supply_voltage_v":3.3,"limit_w":2.0,
 "assumptions":["STM32L432KC: ST DS11451 Rev4 Table26, Range2, 4MHz Flash/ART, 85C MAX; verify actual clock/peripheral configuration.",
 "MB85RS64T: RAMXEED DS501-00051-3v0-E at the firmware's 1MHz SCK point (100uA MAX) and standby MAX (12uA).",
 "TPS3828: TI SLVS165O RevO I_DD maximum with WDI/MR/outputs unconnected; actual WDI pin current and the external 1k pulldown are modeled separately.",
 "WDI pulldown: 3.3V/1k = 3.3mA while high; firmware toggles WDI on each healthy 250ms main-loop cycle, giving a nominal 50/50 steady-state profile. Recovery/fault cycles can change this duty; measure it on hardware.",
 "W25Q16RV Rev J current data is populated where the datasheet matches the mode; the project's 1MHz read current has no matching specified table point.",
 "Regulator losses, board leakage, pull-ups, LEDs, USB/ST-LINK and external loads are not inferred."],
 "components":[
 {"name":"STM32L432KC","source":"ST DS11451 Rev4 Table26 Range2 4MHz Flash/ART 85C MAX","modes":[{"name":"run_4mhz","current_mA":0.8,"duty_cycle":1.0}]},
 {"name":"MB85RS64T","source":"RAMXEED DS501-00051-3v0-E DC characteristics, SCK=1MHz MAX; standby MAX","modes":[{"name":"standby","current_mA":0.012,"duty_cycle":None},{"name":"spi_1mhz_active","current_mA":0.1,"duty_cycle":None}]},
 {"name":"TPS3828-33DBVR","source":"TI SLVS165O RevO I_DD MAX is specified with WDI/MR/outputs unconnected; this is not the board's driven-WDI condition","modes":[{"name":"unconnected_reference_condition_not_board_mode","current_mA":None,"duty_cycle":1.0}]},
 {"name":"TPS3828 WDI input","source":"TI SLVS165O RevO WDI high/low input current maximum 190uA; conservative bound","modes":[{"name":"input_high_or_low_conservative_max","current_mA":0.19,"duty_cycle":1.0}]},
 {"name":"External WDI 1k pull-down path","source":"Firmware watchdog.h/main.c: external 1k pulldown; 3.3V nominal rail; one toggle per healthy 250ms main-loop cycle","modes":[{"name":"WDI_high","current_mA":3.3,"duty_cycle":0.5},{"name":"WDI_low","current_mA":0.0,"duty_cycle":0.5}]},
 {"name":"W25Q16RV NOR","source":"Winbond W25Q16RV Rev J DC table: standby MAX 35uA; page-program/sector-erase MAX 15mA; read currents only specified at 50MHz and above. Firmware SPI1 clock is 1MHz, so actual read current is not specified by these points.","modes":[{"name":"standby","current_mA":0.035,"duty_cycle":None},{"name":"read_at_project_1mhz","current_mA":None,"duty_cycle":None},{"name":"page_program","current_mA":15.0,"duty_cycle":None},{"name":"sector_erase","current_mA":15.0,"duty_cycle":None}]},
 {"name":"MCU enabled peripheral overhead","source":"SPI1, USART, SysTick and board GPIO peripheral-current contribution not isolated in the quoted MCU core-current point","modes":[{"name":"peripheral_activity","current_mA":None,"duty_cycle":None}]},
 {"name":"Board overhead, LEDs, pull-ups and regulator","source":"No complete board-level current budget","modes":[{"name":"combined","current_mA":None,"duty_cycle":None}]}]}

def estimate(m):
 missing=[]; v=m.get("supply_voltage_v"); limit=m.get("limit_w")
 if not isinstance(v,(int,float)) or v<=0: missing.append("supply_voltage_v")
 if not isinstance(limit,(int,float)) or limit<=0: missing.append("limit_w")
 avg=peak=0.0; known=0; rows=[]
 comps=m.get("components")
 if not isinstance(comps,list) or not comps: missing.append("components[]"); comps=[]
 for c in comps:
  name=str(c.get("name","unnamed")); modes=c.get("modes"); complete=True; duty_sum=ca=cp=0.0; known_modes=[]
  if not isinstance(modes,list) or not modes: missing.append(f"{name}: modes[]"); continue
  for mode in modes:
   mn=str(mode.get("name","unnamed")); cur=mode.get("current_mA"); duty=mode.get("duty_cycle")
   if not isinstance(cur,(int,float)) or cur<0: missing.append(f"{name}.{mn}: manufacturer_max_current_mA"); complete=False; continue
   cp=max(cp,float(cur))
   if not isinstance(duty,(int,float)) or not 0<=duty<=1: missing.append(f"{name}.{mn}: duty_cycle"); complete=False; continue
   duty_sum+=float(duty); ca+=float(cur)*float(duty); known_modes.append(mn)
  if abs(duty_sum-1)>1e-6: missing.append(f"{name}: duty_cycles_sum_to_1 (got {duty_sum:.6f})"); complete=False
  if known_modes: avg+=ca; known+=1
  if cp>0.0: peak+=cp
  rows.append({"name":name,"complete":complete,"known_average_current_mA":round(ca,6),"known_peak_current_mA":round(cp,6),"known_modes":known_modes})
 complete=not missing; avg_w=v*avg/1000 if isinstance(v,(int,float)) and v>0 else None; peak_w=v*peak/1000 if isinstance(v,(int,float)) and v>0 else None
 status=("PASS" if avg_w is not None and peak_w is not None and avg_w<=limit and peak_w<=limit else "FAIL") if complete else "INCOMPLETE"
 return {"profile":m.get("profile","unnamed"),"status":status,"evidence_class":"datasheet-bounded model, not physical measurement",
 "supply_voltage_v":v,"power_limit_w":limit,"known_component_count":known,"known_average_current_mA":round(avg,6),
 "known_average_power_w":round(avg_w,9) if avg_w is not None else None,
 "known_component_peak_sum_current_mA":round(peak,6),"known_component_peak_sum_power_w":round(peak_w,9) if peak_w is not None else None,
 "missing_inputs":sorted(set(missing)),"components":rows,"pass_claim_permitted":complete and status=="PASS"}

def main():
 p=argparse.ArgumentParser(description=__doc__); p.add_argument("--manifest",type=Path); p.add_argument("--out",type=Path); a=p.parse_args()
 m=json.loads(a.manifest.read_text()) if a.manifest else default_manifest(); r=estimate(m); s=json.dumps(r,indent=2,sort_keys=True)+"\n"
 if a.out: a.out.parent.mkdir(parents=True,exist_ok=True); a.out.write_text(s)
 print(s,end=""); return 2 if r["status"]=="FAIL" else 0
if __name__=="__main__": raise SystemExit(main())
