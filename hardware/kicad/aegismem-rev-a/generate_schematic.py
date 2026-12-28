from pathlib import Path
import csv
import os
from kicad_sch_api import create_schematic
from kicad_sch_api.library.cache import get_symbol_cache

OUT = Path(r"D:\Development\AegisMem-KiCad\Self-Healing-Embedded-System\hardware\kicad\aegismem-rev-a")
OUT.mkdir(parents=True, exist_ok=True)
LIB = Path(r"C:\Program Files\KiCad\10.0\share\kicad\symbols")
os.environ["HOME"] = str(OUT)
os.environ["USERPROFILE"] = str(OUT)
cache = get_symbol_cache()
for name in ["MCU_ST_STM32L4","Memory_Flash","Memory_NVRAM","Power_Supervisor","Connector_Generic","Device","Switch","Connector","power"]:
    if not cache.add_library_path(LIB / (name + ".kicad_sym")):
        raise RuntimeError("Could not load KiCad symbol library: " + name)

sch = create_schematic("AegisMem Rev A")
parts = {}
def add(ref, lib, val, pos, fp):
    parts[ref] = sch.components.add(lib, ref, val, position=pos, footprint=fp)
    return parts[ref]
def label_pin(ref, pin, net):
    c = parts[ref]
    p = c.get_pin_position(str(pin))
    if p is None: raise RuntimeError(f"Missing pin {ref}.{pin}")
    pd = next(x for x in c.pins if x.number == str(pin))
    rot = (180.0 - pd.rotation) % 360.0
    sch.labels.add(net, (p.x, 2*c.position.y - p.y), rotation=rot, size=1.0)

add("U1","MCU_ST_STM32L4:STM32L432KCUx","STM32L432KCU6",(135,105),"Package_DFN_QFN:QFN-32-1EP_5x5mm_P0.5mm_EP3.45x3.45mm")
add("U2","Memory_Flash:W25Q16JVSS","W25Q16JVSS",(65,70),"Package_SO:SOIC-8_5.3x5.3mm_P1.27mm")
add("U3","Memory_NVRAM:MB85RS64","MB85RS64V",(65,135),"Package_SO:SOIC-8_3.9x4.9mm_P1.27mm")
add("U4","Power_Supervisor:TPS3823-xxDBV","TPS3823-33DBVR",(200,70),"Package_TO_SOT_SMD:SOT-23-5")
add("J1","Connector_Generic:Conn_01x05","SWD / DEBUG",(230,115),"Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical")
add("J2","Connector_Generic:Conn_01x04","UART TELEMETRY",(230,150),"Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical")
add("J3","Connector_Generic:Conn_01x02","3V3 INPUT ONLY",(65,180),"Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical")
add("J4","Connector_Generic:Conn_01x02","NOR CS FAULT LINK",(165,160),"Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical")
add("J5","Connector_Generic:Conn_01x02","FRAM CS FAULT LINK",(165,180),"Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical")
add("P1","power:PWR_FLAG","PWR_FLAG",(50,180),"")
add("P2","power:PWR_FLAG","PWR_FLAG",(50,198),"")

resistors = [
 ("R1","10k","NOR_WP_N","+3V3",(95,70)),("R2","10k","NOR_HOLD_N","+3V3",(110,70)),
 ("R3","10k","FRAM_WP_N","+3V3",(95,135)),("R4","10k","FRAM_HOLD_N","+3V3",(110,135)),
 ("R5","10k","RESET_N","+3V3",(175,110)),("R6","10k","MR_N","+3V3",(185,60)),
 ("R8","10k","NOR_CS_N","+3V3",(125,70)),("R9","10k","FRAM_CS_N","+3V3",(125,135)),("R10","10k","BOOT0","GND",(150,40)),
 ("R11","1k","FAULT_LED_A","+3V3",(185,150)),("R12","1k","RECOVERED_LED_A","+3V3",(185,165)),
 ("R13","1k","PWR_LED_A","+3V3",(185,180)),("R14","0.1R 1%","+3V3","VIN_3V3",(105,180))]
for ref,val,net,rail,pos in resistors:
    fp = "Resistor_SMD:R_1206_3216Metric" if ref == "R14" else "Resistor_SMD:R_0603_1608Metric"
    add(ref,"Device:R",val,pos,fp)
    label_pin(ref,"1",rail); label_pin(ref,"2",net)

add("D1","Device:LED","FAULT RED",(205,150),"LED_SMD:LED_0603_1608Metric")
label_pin("D1","1","FAULT_LED_N"); label_pin("D1","2","FAULT_LED_A")
add("D2","Device:LED","RECOVERED GREEN",(205,165),"LED_SMD:LED_0603_1608Metric")
label_pin("D2","1","RECOVERED_LED_N"); label_pin("D2","2","RECOVERED_LED_A")
add("D3","Device:LED","POWER GREEN",(205,180),"LED_SMD:LED_0603_1608Metric")
label_pin("D3","1","GND"); label_pin("D3","2","PWR_LED_A")
add("SW1","Switch:SW_Push","RESET",(205,130),"Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2")
label_pin("SW1","1","MR_N"); label_pin("SW1","2","GND")
for i,net in enumerate(["VIN_3V3","+3V3","GND","RESET_N","SPI_SCK","SPI_MOSI","SPI_MISO","NOR_CS_N","FRAM_CS_N"],1):
    add("TP"+str(i),"Connector:TestPoint",net,(270,80+i*12),"TestPoint:TestPoint_Pad_D1.0mm")
    label_pin("TP"+str(i),"1",net)

caps = [("C1","100nF",(135,60)),("C2","100nF",(40,70)),("C3","100nF",(40,135)),("C4","100nF",(220,70)),("C5","4.7uF",(90,180)),("C6","100nF",(150,60)),("C7","100nF",(150,50)),("C8","1uF",(160,50))]
for ref,val,pos in caps:
    add(ref,"Device:C",val,pos,"Capacitor_SMD:C_0603_1608Metric")
    label_pin(ref,"1","+3V3"); label_pin(ref,"2","GND")

mcu = {"1":"+3V3","17":"+3V3","5":"+3V3","16":"GND","32":"GND","33":"GND","31":"BOOT0",
 "4":"RESET_N","6":"FAULT_LED_N","7":"RECOVERED_LED_N","10":"NOR_CS_MCU","11":"SPI_SCK","12":"SPI_MISO","13":"SPI_MOSI",
 "14":"FRAM_CS_MCU","15":"WDI","19":"UART_TX","20":"UART_RX","23":"SWDIO","24":"SWCLK"}
for pin,net in mcu.items(): label_pin("U1",pin,net)
label_pin("P1","1","+3V3"); label_pin("P2","1","GND")
for pin in ["2","3","6","7","8","9","18","21","22","25","26","27","28","29","30"]:
    c=parts["U1"]; p=c.get_pin_position(pin); sch.no_connects.add((p.x,2*c.position.y-p.y))
for pin,net in {"1":"NOR_CS_N","2":"SPI_MISO","3":"NOR_WP_N","4":"GND","5":"SPI_MOSI","6":"SPI_SCK","7":"NOR_HOLD_N","8":"+3V3"}.items():
    label_pin("U2",pin,net)
for pin,net in {"1":"FRAM_CS_N","2":"SPI_MISO","3":"FRAM_WP_N","4":"GND","5":"SPI_MOSI","6":"SPI_SCK","7":"FRAM_HOLD_N","8":"+3V3"}.items():
    label_pin("U3",pin,net)
for pin,net in {"1":"RESET_N","2":"GND","3":"MR_N","4":"WDI","5":"+3V3"}.items():
    label_pin("U4",pin,net)
for pin,net in {"1":"+3V3","2":"SWDIO","3":"SWCLK","4":"RESET_N","5":"GND"}.items():
    label_pin("J1",pin,net)
for pin,net in {"1":"+3V3","2":"GND","3":"UART_TX","4":"UART_RX"}.items():
    label_pin("J2",pin,net)
for pin,net in {"1":"VIN_3V3","2":"GND"}.items(): label_pin("J3",pin,net)
for pin,net in {"1":"NOR_CS_MCU","2":"NOR_CS_N"}.items(): label_pin("J4",pin,net)
for pin,net in {"1":"FRAM_CS_MCU","2":"FRAM_CS_N"}.items(): label_pin("J5",pin,net)

for ref,net,rail,pos in [("C9","RESET_N","GND",(180,95))]:
    add(ref,"Device:C","100nF",pos,"Capacitor_SMD:C_0603_1608Metric"); label_pin(ref,"1",net); label_pin(ref,"2",rail)
sch.texts.add("AEGISMEM | SELF-HEALING MEMORY CONTROLLER | REV A",(45,22),size=2.0,bold=True)
sch.texts.add("3V3 REGULATED INPUT ONLY - NO 5V INPUT",(45,30),size=1.4,bold=True)
sch.texts.add("SPI NOR STORAGE",(45,48),size=1.3,bold=True)
sch.texts.add("SPI FRAM JOURNAL",(45,115),size=1.3,bold=True)
sch.texts.add("MCU CONTROL",(120,82),size=1.3,bold=True)
sch.texts.add("WATCHDOG / RESET",(180,45),size=1.3,bold=True)
sch.texts.add("DEBUG / TELEMETRY",(205,100),size=1.3,bold=True)
sch.texts.add("POWER ENTRY",(45,170),size=1.3,bold=True)
sch.texts.add("SPI1: PA5=SCK  PA6=MISO  PA7=MOSI | PA4=NOR_CS | PB0=FRAM_CS",(45,190),size=1.2)
sch.texts.add("USART1: PA9=TX PA10=RX | SWD: PA13=SWDIO PA14=SWCLK",(45,196),size=1.2)
sch.texts.add("Prototype. Verify exact orderable suffixes, pinouts and ratings before fabrication.",(45,202),size=1.1)

issues = sch.validate()
sch_path = OUT / "aegismem-rev-a.kicad_sch"
sch.save(str(sch_path))
# project file is maintained by hand in KiCad; do not overwrite it here

pin_rows = [["Signal / component","Pin number","Net","Function"],
 ["U1 PA0","6","FAULT_LED_N","Fault status LED, active-low sink"],
 ["U1 PA1","7","RECOVERED_LED_N","Recovery-complete LED, active-low sink"],
 ["U1 PA4","10","NOR_CS_MCU","NOR chip-select via removable J4 link"],
 ["U1 PA5","11","SPI_SCK","Shared SPI clock"],
 ["U1 PA6","12","SPI_MISO","Shared SPI data from memories"],
 ["U1 PA7","13","SPI_MOSI","Shared SPI data to memories"],
 ["U1 PB0","14","FRAM_CS_MCU","FRAM chip-select via removable J5 link"],
 ["U1 PB1","15","WDI","TPS3823 watchdog input; firmware may service it"],
 ["U1 PA9","19","UART_TX","USART1 telemetry TX, J2 pin 3"],
 ["U1 PA10","20","UART_RX","USART1 telemetry RX, J2 pin 4"],
 ["U1 PA13","23","SWDIO","SWD data, J1 pin 2"],
 ["U1 PA14","24","SWCLK","SWD clock, J1 pin 3"],
 ["U1 NRST","4","RESET_N","Supervisor reset output and SWD reset"],
 ["U1 PH3 / BOOT0","31","BOOT0","10k pull-down to GND"],
 ["U1 VDD / VDDA","1,17 / 5","+3V3","3.3V supply and local decoupling"],
 ["U1 VSS / exposed pad","16,32,33","GND","Ground"],
 ["U2 NOR Flash","1","NOR_CS_N","Chip select; pulled high by R8"],
 ["U2 NOR Flash","2","SPI_MISO","Data from NOR"],
 ["U2 NOR Flash","3","3V3","WP# pulled high"],
 ["U2 NOR Flash","4","GND","Ground"],
 ["U2 NOR Flash","5","SPI_MOSI","Data to NOR"],
 ["U2 NOR Flash","6","SPI_SCK","SPI clock"],
 ["U2 NOR Flash","7","3V3","HOLD# pulled high"],
 ["U2 NOR Flash","8","+3V3","Power"],
 ["U3 FRAM","1","FRAM_CS_N","Chip select; pulled high by R9"],
 ["U3 FRAM","2","SPI_MISO","Data from FRAM"],
 ["U3 FRAM","3","+3V3","WP# pulled high"],
 ["U3 FRAM","4","GND","Ground"],
 ["U3 FRAM","5","SPI_MOSI","Data to FRAM"],
 ["U3 FRAM","6","SPI_SCK","SPI clock"],
 ["U3 FRAM","7","+3V3","HOLD# pulled high"],
 ["U3 FRAM","8","+3V3","Power"],
 ["U4 TPS3823","1","RESET_N","Active-low reset output"],
 ["U4 TPS3823","2","GND","Ground"],
 ["U4 TPS3823","3","MR_N","Manual reset input; pulled high"],
 ["U4 TPS3823","4","WDI","Watchdog input; no fixed pull-down"],
 ["U4 TPS3823","5","+3V3","Power"],
 ["J1 SWD","1","3V3","Programmer reference voltage"],
 ["J1 SWD","2","SWDIO","Debug data"],
 ["J1 SWD","3","SWCLK","Debug clock"],
 ["J1 SWD","4","RESET_N","Target reset"],
 ["J1 SWD","5","GND","Ground"],
 ["J2 UART","1","3V3","UART adapter reference voltage"],
 ["J2 UART","2","GND","Ground"],
 ["J2 UART","3","UART_TX","Board transmit"],
 ["J2 UART","4","UART_RX","Board receive"],
 ["J3 power","1","VIN_3V3","Regulated 3.3V input; before R14"],
 ["J3 power","2","GND","Power return"],
 ["R14 shunt","1","VIN_3V3","Input side of 0.1-ohm shunt"],
 ["R14 shunt","2","+3V3","System side of 0.1-ohm shunt"],
 ["J4 NOR link","1","NOR_CS_MCU","MCU side; fit jumper to connect"],
 ["J4 NOR link","2","NOR_CS_N","NOR side; remove jumper to isolate"],
 ["J5 FRAM link","1","FRAM_CS_MCU","MCU side; fit jumper to connect"],
 ["J5 FRAM link","2","FRAM_CS_N","FRAM side; remove jumper to isolate"],
 ["SW1 reset","1","MR_N","Press to request reset"],
 ["SW1 reset","2","GND","Ground"],
 ["TP1","1","VIN_3V3","Current-shunt input test point"],
 ["TP2","1","+3V3","Current-shunt output test point"],
 ["TP3","1","GND","Ground test point"],
 ["TP4","1","RESET_N","Reset test point"],
 ["TP5","1","SPI_SCK","SPI clock test point"],
 ["TP6","1","SPI_MOSI","SPI data-to-memory test point"],
 ["TP7","1","SPI_MISO","SPI data-from-memory test point"],
 ["TP8","1","NOR_CS_N","NOR chip-select test point"],
 ["TP9","1","FRAM_CS_N","FRAM chip-select test point"]]
with (OUT/"pin-map.csv").open("w",newline="",encoding="utf-8") as f: csv.writer(f).writerows(pin_rows)

bom = [["Reference","Qty","Value / MPN","Footprint","Notes"],
 ["U1",1,"STM32L432KCU6","UFQFPN32 5x5mm EP3.45","ST datasheet pinout checked; verify orderable suffix before purchase"],
 ["U2",1,"W25Q16JVSS","SOIC-8 208mil / 5.3mm","SPI NOR, 16Mbit = 2MiB; WP and HOLD pulled high"],
 ["U3",1,"MB85RS64V","SOP-8 150mil / 3.9mm","SPI FRAM, 64Kbit = 8KiB; for journal/metadata, not full NOR mirror"],
 ["U4",1,"TPS3823-33DBVR","SOT-23-5","2.93V supervisor, active-low push-pull reset, 1.6s watchdog"],
 ["J1",1,"SWD 1x5","2.54mm vertical header","3V3, SWDIO, SWCLK, NRST, GND"],
 ["J2",1,"UART 1x4","2.54mm vertical header","3V3, GND, TX, RX"],
 ["J3",1,"3V3 input 1x2","2.54mm vertical header","Regulated 3.3V only; observe silkscreen polarity; no reverse protection"],
 ["J4",1,"NOR CS fault link","2.54mm 1x2 header","Remove shunt to disconnect NOR chip-select"],
 ["J5",1,"FRAM CS fault link","2.54mm 1x2 header","Remove shunt to disconnect FRAM chip-select"],
 ["J4/J5 shunts",2,"2.54mm shorting jumper","2-pin jumper cap","Fit one cap to each link header for normal operation"],
 ["R1-R6,R8-R9",8,"10k 1%","0603","Memory control pull-ups, supervisor MR and reset pull-up"],
 ["R10",1,"10k 1%","0603","BOOT0 pull-down"],
 ["R11-R13",3,"1k 1%","0603","LED current limiting"],
 ["R14",1,"0.1 ohm 1%","1206","Series current-sense shunt; measure millivolts across pads"],
 ["C1-C4,C6-C7",6,"100nF X7R","0603","Local bypass capacitors"],
 ["C5",1,"4.7uF X7R","0603","Input bulk capacitor"],
 ["C8",1,"1uF X7R","0603","VDDA local filter"],
 ["C9",1,"100nF X7R","0603","NRST filter; verify against ST reset guidance"],
 ["D1",1,"Red LED (select MPN)","0603","FAULT indicator"],
 ["D2",1,"Green LED (select MPN)","0603","RECOVERED indicator"],
 ["D3",1,"Green LED (select MPN)","0603","POWER indicator"],
 ["SW1",1,"Momentary NO tactile switch","SMD KMR2 class","Pulls supervisor MR low for manual reset"],
 ["TP1-TP9",9,"1.0mm test pads","TestPoint pad D1.0mm","VIN_3V3, +3V3, GND, NRST, SCK, MOSI, MISO, NOR_CS, FRAM_CS"],
 ["H1-H4",4,"M2.5 mounting holes","NPTH 2.7mm","Mechanical holes, isolated from copper"]]
with (OUT/"bom.csv").open("w",newline="",encoding="utf-8") as f: csv.writer(f).writerows(bom)

(OUT/"design-notes.md").write_text("""# AegisMem Rev A — four-layer prototype

## Purpose
A standalone embedded memory-integrity and recovery demonstrator. The STM32 controls external SPI NOR and FRAM, detects data errors in firmware, and records recovery state. This PCB does not itself prove that recovery firmware works.

## Main devices
- U1 STM32L432KCU6: controller.
- U2 W25Q16JVSS: 16-Mbit (2-MiB) SPI NOR Flash.
- U3 MB85RS64V: 64-Kbit (8-KiB) SPI FRAM. FRAM is for journal/metadata and small critical records, not a full mirror of the 2-MiB NOR.
- U4 TPS3823-33DBVR: 3.3-V supervisor, active-low push-pull reset, 2.93-V nominal threshold, 200-ms reset delay and 1.6-s watchdog.

## Board stack-up
Four copper layers:
1. F.Cu — components and signal routing.
2. In1.Cu — dedicated GND plane; no routed signals.
3. In2.Cu — dedicated +3V3 plane; no routed signals.
4. B.Cu — signal routing.
The autorouter is deliberately restricted to F.Cu and B.Cu. Inner planes are added after routing and filled separately.

## MCU allocation
- PA0 (pin 6): FAULT LED.
- PA1 (pin 7): RECOVERED LED.
- PA4 (pin 10): NOR chip-select through removable J4 link.
- PA5/PA6/PA7 (pins 11/12/13): SPI SCK/MISO/MOSI.
- PB0 (pin 14): FRAM chip-select through removable J5 link.
- PB1 (pin 15): TPS3823 WDI.
- PA9/PA10 (pins 19/20): UART TX/RX.
- PA13/PA14 (pins 23/24): SWDIO/SWCLK.
- NRST (pin 4): supervisor reset output and SWD reset.
- PH3/BOOT0 (pin 31): 10k pull-down.

## Watchdog behaviour
R7's fixed 100k pull-down has been removed. TI states that a static WDI level beyond the watchdog timeout triggers reset; a floating WDI input internally generates pulses to prevent an unintended watchdog reset. PB1 remains connected so firmware can deliberately service the watchdog. Firmware must toggle WDI within the 1.6-s timeout if watchdog operation is enabled.

## Power
J3 accepts a regulated 3.3-V input only; 5 V must never be applied. There is no onboard regulator or reverse-polarity protection. R14 is a 0.1-ohm series shunt; measure the voltage across R14 and calculate current using I = V/R. Use a current-limited bench supply and confirm polarity before power-up.

## Fault-injection and observability
- J4 disconnects NOR chip-select when its jumper is removed.
- J5 disconnects FRAM chip-select when its jumper is removed.
- TP1-TP9 expose input/output rails, GND, NRST and SPI/chip-select signals.
- D3 indicates power; D1 indicates fault; D2 indicates recovered state.
- SW1 pulls supervisor MR low for a manual reset.

## Memory limitations
W25Q16JV is 16 Mbit = 2 MiB. MB85RS64V is 64 Kbit = 8 KiB. The FRAM can hold a journal and selected critical records, but cannot mirror the full NOR device. The firmware architecture must define a trusted backup strategy and must never claim recovery where no valid copy exists.

## Datasheet verification references
- ST STM32L432KB/KC datasheet: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
- Winbond W25Q16JV datasheet: https://www.winbond.com/pdf-c9/w25q16jvssiq.pdf
- Fujitsu/RAMXEED MB85RS64V datasheet: https://www.fujitsu.com/uk/Images/MB85RS64V.pdf
- TI TPS382x datasheet: https://www.ti.com/lit/ds/symlink/tps3823.pdf

## Open release gates
- Confirm exact orderable package suffixes and footprints against the purchased reels.
- Confirm selected LED MPNs and tactile-switch MPN.
- Confirm the chosen PCB manufacturer's 0.12-mm minimum track width, 0.20-mm clearance and via capability.
- Review current shunt dissipation and actual load current.
- Run ERC/DRC after every change and inspect the final schematic, copper stack-up and 3D renders.
- Physical power-up, SPI, reset, watchdog and fault-recovery testing remain outstanding.
- This is a prototype design, not yet a fabrication release.
""",encoding="utf-8")
(OUT/"README.md").write_text("""# AegisMem Rev A

Four-layer KiCad prototype for the AegisMem embedded memory-integrity demonstrator.

Open the KiCad project file in KiCad 10. Read design-notes.md, pin-map.csv and bom.csv before ordering components.

Run build_rev_a.ps1 to regenerate the schematic, netlist, PCB, autoroute, ERC and DRC. The autorouter uses only F.Cu/B.Cu; In1.Cu is a dedicated GND plane and In2.Cu is a dedicated +3V3 plane.

Status: electrical design and physical board checks are in progress. No physical board has been assembled or tested. Not a fabrication release.
""",encoding="utf-8")
print("SCHEMATIC",sch_path)
print("COMPONENTS",len(parts),"LABELS",len(list(sch.labels.all())))
print("API_VALIDATION_ISSUES",len(issues))
for issue in issues[:25]: print("ISSUE",issue)
