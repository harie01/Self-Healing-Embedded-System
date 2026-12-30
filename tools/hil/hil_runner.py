#!/usr/bin/env python3
"""
S-06 / S-07: Hardware-in-the-Loop (HIL) Telemetry Decoder & Test Runner.

Modes:
  --mock            Run self-test with synthetic UART banner + 0xAA 0x55 binary telemetry frame
                    (runnable immediately with no physical board attached).
  --port COMx       Connect to the Rev B2-J NUCLEO-L432KC ST-LINK VCP (115200 8N1).
                    Requires pyserial (`pip install pyserial`).
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from typing import Dict, Optional

FRAME_SYNC = b"\xAA\x55"
TELEMETRY_PKT_SIZE = 20

EXPECTED_NOR_ID = "0x00EF7015"
EXPECTED_FRAM_ID = "0x047F2303"


def crc32c(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for value in data:
        crc ^= value
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82F63B78 if (crc & 1) else 0)
    return crc ^ 0xFFFFFFFF


def parse_banner(text: str) -> Dict[str, Optional[str]]:
    def grab(label: str) -> Optional[str]:
        m = re.search(rf"{re.escape(label)}\s*:\s*0[xX]([0-9A-Fa-f]+)", text)
        return ("0x" + m.group(1).upper()) if m else None

    return {
        "nor_id": grab("NOR JEDEC ID"),
        "fram_id": grab("FRAM RDID"),
        "vdd_hex": grab("VDD (mV hex)"),
        "temp_hex": grab("MCU DIE dC"),
    }


def decode_telemetry_frame(raw: bytes) -> Dict[str, object]:
    if len(raw) != 2 + TELEMETRY_PKT_SIZE:
        raise ValueError(f"Expected {2 + TELEMETRY_PKT_SIZE} bytes, got {len(raw)}")
    if raw[:2] != FRAME_SYNC:
        raise ValueError(f"Bad sync bytes: {raw[:2].hex()}")
    pkt = raw[2:]
    magic = struct.unpack_from("<H", pkt, 0)[0]
    seq = struct.unpack_from("<H", pkt, 2)[0]
    stored_crc = struct.unpack_from("<I", pkt, 16)[0]
    calculated_crc = crc32c(pkt[:16])
    if stored_crc != calculated_crc:
        raise ValueError(
            f"Telemetry CRC32C mismatch: stored=0x{stored_crc:08X}, "
            f"calculated=0x{calculated_crc:08X}"
        )
    return {
        "magic": f"0x{magic:04X}",
        "seq": seq,
        "len": len(pkt),
        "raw_hex": pkt.hex(),
        "crc32c": f"0x{stored_crc:08X}",
        "crc32c_ok": True,
    }


def run_mock_selftest() -> int:
    sample_banner = (
        "\r\n=== AegisMem Rev B2-J (NUCLEO-L432KC) ===\r\n"
        "RESET CAUSE  : 0x00000004\r\n"
        "NOR JEDEC ID : 0x00EF7015\r\n"
        "FRAM RDID    : 0x047F2303\r\n"
        "VDD (mV hex) : NA\r\n"
        "MCU DIE dC   : NA\r\n"
        "CURRENT (mA) : NA (not measured by Rev B2-J firmware)\r\n"
    )
    info = parse_banner(sample_banner)
    assert info["nor_id"] == EXPECTED_NOR_ID, f"Unexpected NOR ID: {info['nor_id']}"
    assert info["fram_id"] == EXPECTED_FRAM_ID, f"Unexpected FRAM ID: {info['fram_id']}"
    wrong_parts = parse_banner("NOR JEDEC ID : 0x00EF4015\nFRAM RDID : 0x047F0302\n")
    assert (wrong_parts["nor_id"] != EXPECTED_NOR_ID and
            wrong_parts["fram_id"] != EXPECTED_FRAM_ID), "Legacy memory IDs must not pass Rev B2-J HIL"
    assert info["vdd_hex"] is None and info["temp_hex"] is None

    mock_pkt = bytearray(TELEMETRY_PKT_SIZE)
    struct.pack_into("<HH", mock_pkt, 0, 0xA55A, 1)
    struct.pack_into("<I", mock_pkt, 16, crc32c(mock_pkt[:16]))
    valid_frame = FRAME_SYNC + bytes(mock_pkt)
    decoded = decode_telemetry_frame(valid_frame)
    assert decoded["magic"] == "0xA55A" and decoded["seq"] == 1
    assert decoded["crc32c_ok"] is True
    corrupt_frame = bytearray(valid_frame)
    corrupt_frame[-1] ^= 0x01
    try:
        decode_telemetry_frame(bytes(corrupt_frame))
    except ValueError:
        pass
    else:
        raise AssertionError("Corrupted telemetry CRC32C was accepted")

    print("=== AegisMem HIL Runner (MOCK SELF-TEST) ===")
    print(f"  NOR ID  : {info['nor_id']} (OK)")
    print(f"  FRAM ID : {info['fram_id']} (OK)")
    print("  VDD     : NA (not measured by current firmware)")
    print("  MCU die : NA (not calibrated on this board revision)")
    print(f"  Packet  : magic={decoded['magic']} seq={decoded['seq']} len={decoded['len']} B")
    print(f"  CRC32C  : {decoded['crc32c']} (valid)")
    print("RESULT: PASS (mock only; NO physical hardware tested)")
    return 0


def run_serial(port: str, baud: int, timeout_s: float) -> int:
    try:
        import serial  # type: ignore
    except ImportError:
        print("ERROR: pyserial not installed. Run: pip install pyserial", file=sys.stderr)
        return 1

    print(f"Opening {port} @ {baud} baud (timeout={timeout_s}s)...")
    with serial.Serial(port, baudrate=baud, timeout=timeout_s) as ser:
        raw = ser.read(512)

    sync_at = raw.find(FRAME_SYNC)
    banner_raw = raw if sync_at < 0 else raw[:sync_at]
    banner = banner_raw.decode("utf-8", errors="replace")
    print(banner)
    info = parse_banner(banner)
    print("Parsed banner:", info)
    ok = info["nor_id"] == EXPECTED_NOR_ID and info["fram_id"] == EXPECTED_FRAM_ID

    if sync_at >= 0:
        frame = raw[sync_at:sync_at + 2 + TELEMETRY_PKT_SIZE]
        try:
            decoded = decode_telemetry_frame(frame)
            print("Telemetry:", decoded)
        except ValueError as exc:
            print(f"Telemetry frame error: {exc}")
            ok = False
        else:
            if decoded["magic"] != "0xA55A":
                print("Telemetry frame has an unexpected magic value.")
                ok = False
    else:
        print("No complete binary telemetry frame received in this read window.")
        ok = False

    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


def main() -> int:
    parser = argparse.ArgumentParser(description="AegisMem HIL UART runner")
    parser.add_argument("--mock", action="store_true", help="Run synthetic self-test (no hardware needed)")
    parser.add_argument("--port", type=str, default=None, help="Serial port (e.g. COM5 or /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=115200, help="UART baud rate (default 115200)")
    parser.add_argument("--timeout", type=float, default=3.0, help="Serial read timeout in seconds")
    args = parser.parse_args()

    if args.mock:
        return run_mock_selftest()
    if args.port:
        return run_serial(args.port, args.baud, args.timeout)
    parser.print_help()
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
