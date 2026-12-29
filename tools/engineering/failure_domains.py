#!/usr/bin/env python3
"""Deterministic common-cause analysis; no invented FIT probabilities."""
import argparse,json
from pathlib import Path
ARCHITECTURE={
 "physical_domains":{
 "MCU":"Single STM32L432KC runs engine, recovery policy, map and diagnostics.",
 "POWER_3V3":"One shared 3.3V rail feeds MCU, NOR, FRAM and supervisor.",
 "SPI_BUS":"One shared SPI path connects both external memories.",
 "NOR_DIE":"One W25Q16RV die contains Golden Core, active images, backups and spares.",
 "FRAM_DIE":"One MB85RS64T die contains all six journal slots (three logical replicas).",
 "SUPERVISOR":"One TPS3828-33DBVR provides reset/watchdog supervision.",
 "UART_PATH":"One MCU UART/pin path provides serial service diagnostics."},
 "services":{
 "application_read_and_execute":["MCU","POWER_3V3","SPI_BUS","NOR_DIE"],
 "task_backup_recovery":["MCU","POWER_3V3","SPI_BUS","NOR_DIE","FRAM_DIE"],
 "journal_quorum_and_mapping_commit":["MCU","POWER_3V3","SPI_BUS","FRAM_DIE"],
 "golden_core_integrity_and_recovery":["MCU","POWER_3V3","SPI_BUS","NOR_DIE"],
 "watchdog_supervision":["MCU","POWER_3V3","SUPERVISOR"],
 "uart_service_diagnostics":["MCU","POWER_3V3","UART_PATH"]},
 "logical_replica_placement":{"journal_replica_0":"FRAM_DIE","journal_replica_1":"FRAM_DIE","journal_replica_2":"FRAM_DIE","task_active_and_backup":"NOR_DIE","golden_core":"NOR_DIE"},
 "limitations":["TMR journal replicas on one FRAM package do not tolerate package loss.",
 "Active and backup images on one NOR die do not tolerate NOR package loss.",
 "Golden Core is not an independent recovery authority when it shares the NOR die.",
 "MCU, shared rail and SPI are common cut sets.",
 "No FIT rates, diagnostic coverage or independence probabilities are supplied; probability is omitted."]}
def analyze(model=ARCHITECTURE):
 services=model["services"]; impacts=[]
 for domain,desc in model["physical_domains"].items():
  lost=sorted(s for s,req in services.items() if domain in req)
  impacts.append({"failed_domain":domain,"description":desc,"lost_services":lost,"lost_service_count":len(lost),"remaining_service_count":len(services)-len(lost)})
 impacts.sort(key=lambda x:(-x["lost_service_count"],x["failed_domain"]))
 return {"evidence_class":"architecture dependency model; not FMEDA or field reliability data","service_count":len(services),"physical_domain_count":len(model["physical_domains"]),
 "single_domain_impacts":impacts,"logical_replica_placement":model["logical_replica_placement"],"limitations":model["limitations"]}
def main():
 p=argparse.ArgumentParser(description=__doc__); p.add_argument("--out",type=Path); a=p.parse_args(); r=analyze(); s=json.dumps(r,indent=2,sort_keys=True)+"\n"
 if a.out: a.out.parent.mkdir(parents=True,exist_ok=True); a.out.write_text(s)
 print(s,end=""); return 0
if __name__=="__main__": raise SystemExit(main())
