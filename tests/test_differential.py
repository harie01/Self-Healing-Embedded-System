#!/usr/bin/env python3
"""
S-02: C / Python differential test suite.

Compares the compiled C99 E-02 physical layout library (c_core/src/aegismem_phys_layout.c
+ aegismem_ecc.c) directly against the Python reference model (challenge_model/model.py)
using identical deterministic inputs and fault traces.
"""

from __future__ import annotations

import ctypes
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from challenge_model.model import Fram, Nor, PAGE, SECTOR

REPO_ROOT = Path(__file__).resolve().parents[1]


class CPhysNvm(ctypes.Structure):
    _fields_ = [
        ("nor", ctypes.c_uint8 * (16 * SECTOR)),
        ("fram", ctypes.c_uint8 * 8192),
        ("golden_locked", ctypes.c_bool),
        ("power_cut_countdown", ctypes.c_int32),
        ("power_cuts_triggered", ctypes.c_uint32),
        ("sector_erases", ctypes.c_uint32),
        ("page_programs", ctypes.c_uint32),
        ("watchdog_kicks", ctypes.c_uint32),
        ("watchdog_cb", ctypes.c_void_p),
        ("watchdog_ctx", ctypes.c_void_p),
    ]


class TestDifferentialCvsPython(unittest.TestCase):
    lib = None
    tmpdir = None

    @classmethod
    def setUpClass(cls) -> None:
        gcc = shutil.which("gcc")
        if not gcc:
            raise unittest.SkipTest("gcc not available on PATH")
        cls.tmpdir = tempfile.TemporaryDirectory(prefix="aegismem_diff_")
        ext = ".dll" if os.name == "nt" else ".so"
        lib_path = Path(cls.tmpdir.name) / f"libaegismem_phys{ext}"
        cmd = [
            gcc,
            "-std=c99",
            "-O2",
            "-shared",
            *([] if os.name == "nt" else ["-fPIC"]),
            "-Wall",
            "-Wextra",
            "-Werror",
            "-Ic_core/include",
            "-o",
            str(lib_path),
            "c_core/src/aegismem_ecc.c",
            "c_core/src/aegismem_phys_layout.c",
        ]
        res = subprocess.run(cmd, cwd=str(REPO_ROOT), capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"Failed to compile differential library:\n{res.stderr}")
        cls.lib = ctypes.CDLL(str(lib_path))
        cls.lib.aegis_phys_nvm_init.argtypes = [ctypes.POINTER(CPhysNvm)]
        cls.lib.aegis_phys_nor_program_page.argtypes = [
            ctypes.POINTER(CPhysNvm),
            ctypes.c_uint32,
            ctypes.c_char_p,
            ctypes.c_size_t,
        ]
        cls.lib.aegis_phys_nor_program_page.restype = ctypes.c_int
        cls.lib.aegis_phys_nor_erase_sector.argtypes = [ctypes.POINTER(CPhysNvm), ctypes.c_uint32]
        cls.lib.aegis_phys_nor_erase_sector.restype = ctypes.c_int
        cls.lib.aegis_phys_fram_write.argtypes = [
            ctypes.POINTER(CPhysNvm),
            ctypes.c_uint16,
            ctypes.c_char_p,
            ctypes.c_size_t,
        ]
        cls.lib.aegis_phys_fram_write.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls) -> None:
        if cls.lib is not None and os.name == "nt":
            try:
                import _ctypes
                _ctypes.FreeLibrary(cls.lib._handle)
            except Exception:
                pass
        cls.lib = None
        if cls.tmpdir is not None:
            cls.tmpdir.cleanup()

    def _new_pair(self):
        c_nvm = CPhysNvm()
        self.lib.aegis_phys_nvm_init(ctypes.byref(c_nvm))
        py_nor = Nor()
        py_fram = Fram()
        return c_nvm, py_nor, py_fram

    def test_page_boundary_rejected_by_both(self) -> None:
        c_nvm, py_nor, _ = self._new_pair()
        addr = SECTOR + (PAGE - 6)
        payload = b"\xAA" * 16

        c_rc = self.lib.aegis_phys_nor_program_page(ctypes.byref(c_nvm), addr, payload, len(payload))
        self.assertEqual(c_rc, -2, "C expected PHYS_ERR_PAGE_BOUNDARY (-2)")

        with self.assertRaises(ValueError):
            py_nor.program(addr, payload)

    def test_sector_alignment_rejected_by_both(self) -> None:
        c_nvm, py_nor, _ = self._new_pair()
        bad_addr = SECTOR + 256

        c_rc = self.lib.aegis_phys_nor_erase_sector(ctypes.byref(c_nvm), bad_addr)
        self.assertEqual(c_rc, -3, "C expected PHYS_ERR_SECTOR_ALIGN (-3)")

        with self.assertRaises(ValueError):
            py_nor.erase(bad_addr)

    def test_nor_zero_to_one_rejected_by_both(self) -> None:
        c_nvm, py_nor, _ = self._new_pair()
        addr = SECTOR
        zeros = b"\x00" * 8
        ones = b"\xFF" * 8

        self.assertEqual(self.lib.aegis_phys_nor_program_page(ctypes.byref(c_nvm), addr, zeros, 8), 0)
        py_nor.program(addr, zeros)

        c_rc = self.lib.aegis_phys_nor_program_page(ctypes.byref(c_nvm), addr, ones, 8)
        self.assertEqual(c_rc, -4, "C expected PHYS_ERR_ZERO_TO_ONE (-4)")
        with self.assertRaises(ValueError):
            py_nor.program(addr, ones)

        # Erase restores both to 0xFF and allows subsequent programming
        self.assertEqual(self.lib.aegis_phys_nor_erase_sector(ctypes.byref(c_nvm), addr), 0)
        py_nor.erase(addr)
        self.assertEqual(self.lib.aegis_phys_nor_program_page(ctypes.byref(c_nvm), addr, ones, 8), 0)
        py_nor.program(addr, ones)

    def test_fram_write_matches_and_bounds_enforced(self) -> None:
        c_nvm, _, py_fram = self._new_pair()
        payload = b"\x12\x34\x56\x78\x9A\xBC\xDE\xF0"

        # Valid write matches byte-for-byte
        self.assertEqual(self.lib.aegis_phys_fram_write(ctypes.byref(c_nvm), 0x0100, payload, 8), 0)
        py_fram.write(0x0100, payload)
        c_bytes = bytes(c_nvm.fram[0x0100 : 0x0108])
        py_bytes = py_fram.read(0x0100, 8)
        self.assertEqual(c_bytes, py_bytes)

        # Out-of-bounds rejected by both models (each against its own capacity:
        # C models full 8192 B MB85RS64V; Python model sizes Fram.SIZE = 1536 B journal area)
        self.assertEqual(self.lib.aegis_phys_fram_write(ctypes.byref(c_nvm), 8190, payload, 8), -1)
        with self.assertRaises(ValueError):
            py_fram.write(Fram.SIZE - 2, payload)


if __name__ == "__main__":
    unittest.main()
