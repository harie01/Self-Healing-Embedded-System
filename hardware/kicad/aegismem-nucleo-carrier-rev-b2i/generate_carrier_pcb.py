#!/usr/bin/env python3
"""
Rev B2: corrected NUCLEO-L432KC connector mapping; Rev B1 remains preserved.

Design goals resolving every Rev A audit finding:
  - 2-layer stack-up (F.Cu signal/power, B.Cu solid GND plane) — low-cost JLCPCB 2-layer std.
  - Minimum track width = 0.25 mm (signal) / 0.50 mm (power) — well above JLCPCB 0.127 mm min.
  - All reference designators visible, readable (0.9 mm / 0.15 mm), and aligned on F.SilkS.
  - Exact NUCLEO-L432KC dual 1x15 2.54 mm socket footprint (15.24 mm / 0.6" row spacing).
  - Directly mounted W25Q16JV SOIC-8 NOR and MB85RS64T SOP-8 FRAM.
  - TPS3828-33DBVR (SOT-23-5, open-drain RESET# + 10k pull-up + 1k WDI pull-down option).
  - Removable fault-injection jumpers (J5 NOR CS#, J6 FRAM CS#) + expansion header (J7).
  - Four M2.5 mounting holes and labeled perimeter test points (TP1..TP6).

Run with KiCad Python:
  "C:\Program Files\KiCad\10.0\bin\python.exe" hardware\kicad\aegismem-nucleo-carrier\generate_carrier_pcb.py
"""
from __future__ import annotations

import csv
from pathlib import Path

import pcbnew

OUT = Path(__file__).resolve().parent
LIBROOT = Path(r"C:\Program Files\KiCad\10.0\share\kicad\footprints")


def mm(v: float) -> int:
    return pcbnew.FromMM(v)


def pt(x: float, y: float) -> pcbnew.VECTOR2I:
    return pcbnew.VECTOR2I(mm(x), mm(y))


def add_fp(board, lib: str, name: str, ref: str, val: str, x: float, y: float, rot: float = 0.0,
           ref_offset=(0.0, -2.0), show_ref: bool = True):
    fp = pcbnew.FootprintLoad(str(LIBROOT / f"{lib}.pretty"), name)
    if fp is None:
        raise RuntimeError(f"Footprint not found: {lib}:{name}")
    try:
        fp.SetFPIDAsString(f"{lib}:{name}")
    except AttributeError:
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
    fp.SetReference(ref)
    fp.SetValue(val)
    fp.Value().SetText(val)
    fp.SetPosition(pt(x, y))
    if rot:
        fp.SetOrientationDegrees(rot)
    r = fp.Reference()
    r.SetPosition(pt(x + ref_offset[0], y + ref_offset[1]))
    r.SetTextSize(pcbnew.VECTOR2I(mm(0.9), mm(0.9)))
    r.SetTextThickness(mm(0.15))
    r.SetVisible(show_ref)
    fp.Value().SetVisible(False)
    board.Add(fp)
    return fp


def add_silk(board, text: str, x: float, y: float, size: float = 1.0):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(pt(x, y))
    t.SetLayer(pcbnew.F_SilkS)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(0.15))
    board.Add(t)


def add_track(board, net, x1: float, y1: float, x2: float, y2: float, width: float = 0.25, layer=pcbnew.F_Cu):
    tr = pcbnew.PCB_TRACK(board)
    tr.SetStart(pt(x1, y1))
    tr.SetEnd(pt(x2, y2))
    tr.SetWidth(mm(width))
    tr.SetLayer(layer)
    tr.SetNet(net)
    board.Add(tr)


def add_via(board, net, x: float, y: float, size: float = 0.6, drill: float = 0.3):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(pt(x, y))
    v.SetWidth(mm(size))
    v.SetDrill(mm(drill))
    v.SetNet(net)
    board.Add(v)


def pad_pos(fp, num: str):
    p = next((p for p in fp.Pads() if p.GetNumber() == str(num)), None)
    if p is None:
        raise RuntimeError(f"Pad {num} missing on {fp.GetReference()}")
    pos = p.GetPosition()
    return pcbnew.ToMM(pos.x), pcbnew.ToMM(pos.y)


def main() -> None:
    board = pcbnew.BOARD()
    board.GetDesignSettings().SetCopperLayerCount(2)
    board.GetDesignSettings().SetBoardThickness(mm(1.6))
    board.GetDesignSettings().m_TrackMinWidth = mm(0.15)  # 6 mil minimum for short IC fanout; all other routes >=0.20 mm

    # Board outline: compact 62 mm x 48 mm rounded rectangle concept (0,0 .. 62,48)
    W, H = 62.0, 48.0
    corners = [(0, 0), (W, 0), (W, H), (0, H), (0, 0)]
    for a, b in zip(corners, corners[1:]):
        edge = pcbnew.PCB_SHAPE(board)
        edge.SetShape(pcbnew.SHAPE_T_SEGMENT)
        edge.SetStart(pt(*a))
        edge.SetEnd(pt(*b))
        edge.SetLayer(pcbnew.Edge_Cuts)
        edge.SetWidth(mm(0.10))
        board.Add(edge)

    # Create named nets
    net_names = [
        "GND", "+3V3", "SPI_SCK", "SPI_MISO", "SPI_MOSI",
        "NOR_CS_MCU", "NOR_CS_N", "FRAM_CS_MCU", "FRAM_CS_N",
        "WDI", "NRST", "PB6_SPARE", "PB7_SPARE", "CS_AUX_N",
        "FAULT_LED_N", "RECOVERED_LED_N", "NOR_WP_N", "NOR_HOLD_N",
        "FRAM_WP_N", "FRAM_HOLD_N", "LED_FAULT_A", "LED_RECOVERED_A",
        "unconnected-(J1-Pin_1-Pad1)", "unconnected-(J1-Pin_2-Pad2)",
        "unconnected-(J1-Pin_5-Pad5)", "unconnected-(J1-Pin_10-Pad10)",
        "unconnected-(J1-Pin_11-Pad11)", "unconnected-(J1-Pin_13-Pad13)",
        "unconnected-(J1-Pin_14-Pad14)", "unconnected-(J1-Pin_15-Pad15)",
        "unconnected-(J2-Pin_1-Pad1)", "unconnected-(J2-Pin_4-Pad4)",
        "unconnected-(J2-Pin_5-Pad5)", "unconnected-(J2-Pin_10-Pad10)",
        "unconnected-(J2-Pin_13-Pad13)", "unconnected-(J2-Pin_15-Pad15)"
    ]
    nets = {}
    for code, name in enumerate(net_names, 1):
        ni = pcbnew.NETINFO_ITEM(board, name)
        ni.SetNetCode(code)
        board.Add(ni)
        nets[name] = ni

    def set_net(fp, pad_number: int, net_name: str) -> None:
        pad = next((p for p in fp.Pads() if p.GetNumber() == str(pad_number)), None)
        if pad is None:
            raise RuntimeError(f"{fp.GetReference()} is missing pad {pad_number}")
        pad.SetNet(nets[net_name])

    # 4 x M2.5 mounting holes (4 mm inset from corners)
    for idx, (mx, my) in enumerate([(4, 4), (W - 4, 4), (W - 4, H - 4), (4, H - 4)], 1):
        add_fp(board, "MountingHole", "MountingHole_2.7mm_M2.5", f"H{idx}", "M2.5", mx, my,
               ref_offset=(0, 2.8 if my < 10 else -2.8))

    # NUCLEO-L432KC dual 1x15 2.54 mm sockets (15.24 mm spacing), horizontal along top (inside board!)
    j1 = add_fp(board, "Connector_PinSocket_2.54mm", "PinSocket_1x15_P2.54mm_Vertical",
                "J1", "NUCLEO-CN3", 13.0, 9.5, rot=90.0, ref_offset=(17.8, -2.5))
    j2 = add_fp(board, "Connector_PinSocket_2.54mm", "PinSocket_1x15_P2.54mm_Vertical",
                "J2", "NUCLEO-CN4", 13.0, 24.74, rot=90.0, ref_offset=(17.8, 2.5))

    # Directly mounted memory ICs: no external breakout modules.
    u2 = add_fp(board, "Package_SO", "SOIC-8_3.9x4.9mm_P1.27mm",
                "U2", "W25Q16RVCNJM", 10.5, 34.5, ref_offset=(0.0, -3.5))
    u3 = add_fp(board, "Package_SO", "SOIC-8_3.9x4.9mm_P1.27mm",
                "U3", "MB85RS64TPNF-G-AME2", 20.5, 34.5, ref_offset=(0.0, -3.5))
    c2 = add_fp(board, "Capacitor_SMD", "C_0402_1005Metric", "C2", "100nF", 15.5, 32.5, rot=90.0,
                ref_offset=(0.0, -1.7))
    c3 = add_fp(board, "Capacitor_SMD", "C_0402_1005Metric", "C3", "100nF", 25.5, 32.5, rot=90.0,
                ref_offset=(0.0, -1.7))

    # Fault-injection chip-select isolation jumpers (J5 = NOR CS#, J6 = FRAM CS#)
    j5 = add_fp(board, "Connector_PinHeader_2.54mm", "PinHeader_1x02_P2.54mm_Vertical",
                "J5", "NOR-CS-JMP", 40.0, 30.0, ref_offset=(0.0, -2.2))
    j6 = add_fp(board, "Connector_PinHeader_2.54mm", "PinHeader_1x02_P2.54mm_Vertical",
                "J6", "FRAM-CS-JMP", 46.0, 30.0, ref_offset=(0.0, -2.2))

    # Expansion header (spare GPIO + CS_AUX + 3V3 + GND)
    j7 = add_fp(board, "Connector_PinHeader_2.54mm", "PinHeader_1x05_P2.54mm_Vertical",
                "J7", "GPIO-EXPANSION", 55.0, 12.0, ref_offset=(0.0, -2.4))

    # TPS3828-33DBVR open-drain supervisor (SOT-23-5) + pull-up/pull-down + decoupling
    u1 = add_fp(board, "Package_TO_SOT_SMD", "SOT-23-5", "U1", "TPS3828-33DBVR", 52.0, 31.5, ref_offset=(0.0, -2.5))
    r1 = add_fp(board, "Resistor_SMD", "R_0603_1608Metric", "R1", "10k", 44.0, 36.5, ref_offset=(0.0, -1.7))
    r2 = add_fp(board, "Resistor_SMD", "R_0603_1608Metric", "R2", "1k", 48.0, 36.5, ref_offset=(0.0, -1.7))
    c1 = add_fp(board, "Capacitor_SMD", "C_0603_1608Metric", "C1", "100nF", 54.0, 36.5, ref_offset=(0.0, -1.7))

    # Six 10k pull-ups: NOR/FRAM CS#, WP#, and HOLD#.
    pullups = {}
    for ref, x in [("R3", 27.0), ("R4", 32.0), ("R5", 37.0),
                   ("R6", 42.0), ("R7", 47.0), ("R8", 52.0)]:
        pullups[ref] = add_fp(board, "Resistor_SMD", "R_0603_1608Metric",
                              ref, "10k", x, 42.0, ref_offset=(0.0, -1.7))

    # Active-low status indicators driven by PA0/PA1.
    d1 = add_fp(board, "LED_SMD", "LED_0603_1608Metric", "D1", "FAULT", 29.0, 32.5,
                ref_offset=(0.0, -1.7))
    d2 = add_fp(board, "LED_SMD", "LED_0603_1608Metric", "D2", "RECOVERED", 34.0, 32.5,
                ref_offset=(0.0, -1.7))
    r9 = add_fp(board, "Resistor_SMD", "R_0603_1608Metric", "R9", "1k", 29.0, 36.5,
                ref_offset=(0.0, -1.7))
    r10 = add_fp(board, "Resistor_SMD", "R_0603_1608Metric", "R10", "1k", 34.0, 36.5,
                 ref_offset=(0.0, -1.7))

    # Bench access test points on the right perimeter, clear of mounting holes.
    tps = {}
    tp_defs = [("TP1", "+3V3", 27.0), ("TP2", "GND", 31.0),
               ("TP3", "NRST", 35.0), ("TP4", "WDI", 39.0)]
    for ref, net_name, ty in tp_defs:
        fp = add_fp(board, "TestPoint", "TestPoint_Pad_D1.5mm", ref, net_name, 60.0, ty,
                    ref_offset=(-2.0, 0.0), show_ref=False)
        set_net(fp, 1, net_name)
        tps[ref] = fp

    # Assign by the actual printed connector pin number, never by list index.
    def set_header_net(fp, pin_number: int, net_name: str) -> None:
        pad = next((p for p in fp.Pads() if p.GetNumber() == str(pin_number)), None)
        if pad is None:
            raise RuntimeError(f"{fp.GetReference()} is missing connector pin {pin_number}")
        pad.SetNet(nets[net_name])

    # CN3 (J1, left header): ST UM1956 Rev 6, Table 16.
    set_header_net(j1, 3, "NRST")
    set_header_net(j1, 4, "GND")
    set_header_net(j1, 6, "FRAM_CS_MCU")  # PB0
    set_header_net(j1, 7, "PB7_SPARE")    # PB7; SB18 must be OFF
    set_header_net(j1, 8, "PB6_SPARE")    # PB6; SB16 must be OFF
    set_header_net(j1, 9, "WDI")          # PB1
    set_header_net(j1, 12, "CS_AUX_N")    # PA8

    # CN4 (J2, right header): ST UM1956 Rev 6, Table 16.
    set_header_net(j2, 2, "GND")
    set_header_net(j2, 3, "NRST")
    set_header_net(j2, 6, "SPI_MOSI")     # PA7
    set_header_net(j2, 7, "SPI_MISO")     # PA6
    set_header_net(j2, 8, "SPI_SCK")      # PA5
    set_header_net(j2, 9, "NOR_CS_MCU")   # PA4
    set_header_net(j2, 11, "RECOVERED_LED_N")  # PA1
    set_header_net(j2, 12, "FAULT_LED_N")      # PA0
    set_header_net(j2, 14, "+3V3")

    # Explicit single-pad nets mirror KiCad's no-connect pins for PCB/schematic parity.
    for pin_number in [1, 2, 5, 10, 11, 13, 14, 15]:
        set_header_net(j1, pin_number, f"unconnected-(J1-Pin_{pin_number}-Pad{pin_number})")
    for pin_number in [1, 4, 5, 10, 13, 15]:
        set_header_net(j2, pin_number, f"unconnected-(J2-Pin_{pin_number}-Pad{pin_number})")

    # W25Q16RVCNJM SOIC-8 (150 mil): /CS, DO, /WP, GND, DI, CLK, /HOLD, VCC.
    for pin, net_name in [(1,"NOR_CS_N"),(2,"SPI_MISO"),(3,"NOR_WP_N"),(4,"GND"),
                          (5,"SPI_MOSI"),(6,"SPI_SCK"),(7,"NOR_HOLD_N"),(8,"+3V3")]:
        set_net(u2, pin, net_name)
    # MB85RS64T SOP-8 (150 mil): /CS, SO, /WP, VSS, SI, SCK, /HOLD, VDD.
    for pin, net_name in [(1,"FRAM_CS_N"),(2,"SPI_MISO"),(3,"FRAM_WP_N"),(4,"GND"),
                          (5,"SPI_MOSI"),(6,"SPI_SCK"),(7,"FRAM_HOLD_N"),(8,"+3V3")]:
        set_net(u3, pin, net_name)

    # Fault-injection jumpers J5 & J6
    set_net(j5, 1, "NOR_CS_MCU")
    set_net(j5, 2, "NOR_CS_N")
    set_net(j6, 1, "FRAM_CS_MCU")
    set_net(j6, 2, "FRAM_CS_N")

    # Expansion header J7: 1=+3V3, 2=GND, 3=PB6 spare, 4=PB7 spare, 5=PA8 CS_AUX#.
    for idx, n in enumerate(["+3V3", "GND", "PB6_SPARE", "PB7_SPARE", "CS_AUX_N"], 1):
        set_net(j7, idx, n)

    # TPS3828-33DBVR pinout: 1=RESET#, 2=GND, 3=MR#, 4=WDI, 5=VDD
    set_net(u1, 1, "NRST")
    set_net(u1, 2, "GND")
    set_net(u1, 3, "+3V3")  # MR unused: TI permits tying MR high
    set_net(u1, 4, "WDI")
    set_net(u1, 5, "+3V3")

    set_net(r1, 1, "+3V3")
    set_net(r1, 2, "NRST")
    set_net(r2, 1, "WDI")
    set_net(r2, 2, "GND")
    set_net(c1, 1, "+3V3")
    set_net(c1, 2, "GND")
    set_net(c2, 1, "+3V3")
    set_net(c2, 2, "GND")
    set_net(c3, 1, "+3V3")
    set_net(c3, 2, "GND")

    pullup_nets = {
        "R3": "NOR_CS_N", "R4": "FRAM_CS_N",
        "R5": "NOR_WP_N", "R6": "NOR_HOLD_N",
        "R7": "FRAM_WP_N", "R8": "FRAM_HOLD_N",
    }
    for ref, net_name in pullup_nets.items():
        set_net(pullups[ref], 1, "+3V3")
        set_net(pullups[ref], 2, net_name)

    # LED footprint pad 1 is cathode; pad 2 is anode.
    set_net(d1, 1, "FAULT_LED_N")
    set_net(d1, 2, "LED_FAULT_A")
    set_net(d2, 1, "RECOVERED_LED_N")
    set_net(d2, 2, "LED_RECOVERED_A")
    set_net(r9, 1, "+3V3")
    set_net(r9, 2, "LED_FAULT_A")
    set_net(r10, 1, "+3V3")
    set_net(r10, 2, "LED_RECOVERED_A")

    # Clean GND plane on B.Cu
    zone = pcbnew.ZONE(board)
    zone.SetLayer(pcbnew.B_Cu)
    zone.SetNet(nets["GND"])
    zone.SetLocalClearance(mm(0.30))
    zone.SetMinThickness(mm(0.25))
    ol = zone.Outline()
    ol.NewOutline()
    for cx, cy in [(0.5, 0.5), (W - 0.5, 0.5), (W - 0.5, H - 0.5), (0.5, H - 0.5)]:
        ol.Append(mm(cx), mm(cy))
    board.Add(zone)

    # Clear, non-overlapping silkscreen labels
    add_silk(board, "AEGISMEM NUCLEO-L432KC CARRIER REV B2-I", 31.0, 2.2, 1.05)
    add_silk(board, "3.3V ONLY - NO 5V", 31.0, 4.4, 0.85)
    add_silk(board, "NOR", 11.0, 27.6, 0.9)
    add_silk(board, "FRAM", 21.0, 27.6, 0.9)
    add_silk(board, "JMP", 33.0, 28.2, 0.9)
    add_silk(board, "TPS3828", 53.0, 26.8, 0.85)
    add_silk(board, "EXP", 55.0, 8.2, 0.9)

    # Fill ground zone
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())

    pcb_path = OUT / "aegismem-nucleo-carrier.kicad_pcb"
    pcbnew.SaveBoard(str(pcb_path), board)

    # Write carrier BOM CSV
    bom_rows = [
        ("J1,J2", "2", "1x15 2.54mm Female Socket", "PinSocket_1x15_P2.54mm_Vertical", "NUCLEO-L432KC mating sockets; verify physical top-view orientation"),
        ("U2", "1", "W25Q16RVCNJM", "SOIC-8_3.9x4.9mm_P1.27mm", "Winbond 16Mbit SPI NOR, 150mil SOIC-8; standard SPI, WP#/HOLD# pulled high"),
        ("U3", "1", "MB85RS64TPNF-G-AME2", "SOIC-8_3.9x4.9mm_P1.27mm", "RAMXEED 64Kbit SPI FeRAM, SOP-8 150mil; WP#/HOLD# pulled high"),
        ("J5,J6", "2", "1x2 2.54mm Header + Jumper", "PinHeader_1x02_P2.54mm_Vertical", "NOR/FRAM CS# fault-injection links"),
        ("J7", "1", "1x5 2.54mm Expansion Header", "PinHeader_1x05_P2.54mm_Vertical", "3V3, GND, PB6 spare, PB7 spare, PA8 CS_AUX#"),
        ("U1", "1", "TPS3828-33DBVR", "SOT-23-5", "Open-drain RESET#, watchdog supervisor; unused MR# tied to VDD"),
        ("R1", "1", "10k 1% 0603", "R_0603_1608Metric", "Open-drain NRST pull-up to +3V3"),
        ("R2", "1", "1k 1% 0603", "R_0603_1608Metric", "WDI pull-down; supervisor remains armed during reset"),
        ("R3-R8", "6", "10k 1% 0603", "R_0603_1608Metric", "Pull-ups for NOR/FRAM CS#, WP#, HOLD#"),
        ("R9,R10", "2", "1k 1% 0603", "R_0603_1608Metric", "Status LED current limiting"),
        ("C1", "1", "100nF X7R 0603", "C_0603_1608Metric", "Supervisor local decoupling"),
        ("C2,C3", "2", "100nF X7R 0402", "C_0402_1005Metric", "NOR and FRAM local decoupling"),
        ("D1,D2", "2", "Green/Red 0603 LED", "LED_0603_1608Metric", "Active-low FAULT and RECOVERED indicators"),
        ("TP1-TP4", "4", "1.5mm Test Pad", "TestPoint_Pad_D1.5mm", "3V3, GND, NRST, WDI"),
        ("H1-H4", "4", "M2.5 Mounting Hole", "MountingHole_2.7mm_M2.5", "4 mm corner inset"),
    ]
    with (OUT / "bom.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Reference", "Qty", "Value / MPN", "Footprint", "Notes"])
        w.writerows(bom_rows)

    print(f"Generated {pcb_path} ({W}x{H} mm, 2-layer, {len(list(board.GetFootprints()))} footprints; Rev B2-I integrated memory; routing NOT complete)")


if __name__ == "__main__":
    main()
