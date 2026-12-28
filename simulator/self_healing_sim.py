#!/usr/bin/env python3
"""
AegisMem Self-Healing Embedded Memory Simulator
============================================

Embedded memory fault detection, isolation and recovery model
"Self-Healing Embedded Systems When Memory Hardware Fails Permanently"

WHAT THIS PROGRAM IS
--------------------
A software model ("simulation") of a small microcontroller's memory and of the
firmware that protects it. No hardware is needed: run it on a Windows PC in
PyCharm with plain Python 3. Only the standard library is used.

It models 16 logical memory BLOCKS (think of them as 16 numbered lockers).
Each block can suffer a PERMANENT "stuck-at" fault: some bits are physically
frozen at 0 or at 1, so writing to them no longer works. This is different from
a SOFT error, where a bit flips once (for example because of radiation) but the
memory cell itself is still fine and can be rewritten.

Two kinds of firmware are compared:

  Scenario A - a STANDARD WATCHDOG. A watchdog is a timer that reboots the
               chip when the program stops responding. If the program lives in
               permanently broken memory, every reboot lands on the same broken
               block and crashes again: an endless crash-reboot loop.

  Scenario B - the SELF-HEALING ENGINE, which follows four steps:
               1. DETECT    recompute the CRC32 "fingerprint" of each block
               2. ISOLATE   run a write/read-back pattern test (0xAA / 0x55) to
                            prove the fault is permanent, then blacklist the
                            block in a redundant FAULT MAP
               3. RELOCATE  copy a clean backup into a healthy spare block,
                            verify it, and only then switch over (atomic
                            "write -> verify -> switch")
               4. RECOVER   keep telemetry running; if healthy memory runs
                            low, shed OPTIONAL tasks first, and finally fall
                            back to a tiny GOLDEN CORE safe mode

HONEST LIMITS OF THIS SIMULATION (read before quoting numbers to judges)
-----------------------------------------------------------------------
* The "milliseconds" are a SIMULATED timing model (see TIMING MODEL below),
  not measurements from a real chip. Real numbers must come from the ESP32.
* Power is NOT simulated. The <= 2 W budget must be measured on hardware.
* Faults are injected in software. Real stuck-at faults cannot be created
  safely inside a real ESP32's flash, so the hardware demo will emulate them.
* Internal ESP32 flash is read through a cache and is written in sectors; the
  hardware port must adapt the write/read-back test accordingly.

Run the demo:   python simulator/self_healing_sim.py
Run the tests:  python -m unittest discover -s tests -v
"""

import sys
import zlib
from dataclasses import dataclass, field
from enum import IntEnum

# ---------------------------------------------------------------------------
# 1. CONSTANTS
# ---------------------------------------------------------------------------

NUM_BLOCKS = 16          # the simulated memory is split into 16 blocks
BLOCK_SIZE = 256         # each block holds 256 bytes (small, so output is readable)
CRC_SIZE = 4             # the last 4 bytes of every block store its CRC32
PAYLOAD_SIZE = BLOCK_SIZE - CRC_SIZE

PATTERN_A = 0xAA         # 10101010 in binary - checks that every bit can become 1 and 0
PATTERN_B = 0x55         # 01010101 in binary - the opposite pattern
SOFT_RETRY_LIMIT = 2     # soft errors repaired this many times -> block becomes SUSPECT

# Block roles (what a block is used for)
ROLE_FAULT_MAP = "FAULT_MAP"   # holds one redundant copy of the fault map
ROLE_GOLDEN = "GOLDEN"         # holds the tiny golden-core safe-mode program
ROLE_ACTIVE = "ACTIVE"         # currently runs a task
ROLE_BACKUP = "BACKUP"         # clean master copy of a task
ROLE_SPARE = "SPARE"           # empty healthy block, ready to take over

# Fixed block numbers for the protected areas
FAULT_MAP_BLOCKS = (0, 1, 2)   # three copies of the fault map (majority voting)
GOLDEN_BLOCK = 3               # the golden core


# ---------------------------------------------------------------------------
# 2. SMALL ENUMS (named numbers that make the code readable)
# ---------------------------------------------------------------------------

class Status(IntEnum):
    """Health of one block, as recorded in the Fault Map."""
    HEALTHY = 0   # passed its checks
    SUSPECT = 1   # had repeated soft errors; still usable but watched closely
    DEAD = 2      # permanently stuck; blacklisted, never used again


class Priority(IntEnum):
    """How important a task is. Lower number = more important."""
    CRITICAL = 1  # never dropped (telemetry, control)
    OPTIONAL = 2  # dropped first when healthy memory runs low (logging, science)


class Mode(IntEnum):
    """Current state of one task in the Relocation Table."""
    NORMAL = 0     # running from its original block
    RELOCATED = 1  # moved to a spare block after a fault
    SHED = 2       # switched off on purpose to free memory (optional tasks)
    LOST = 3       # a critical task that could not be saved -> golden core takes over


class FaultKind(IntEnum):
    """Result of diagnosing a block."""
    NONE = 0
    SOFT = 1       # CRC wrong, but the cells can still be written correctly
    PERMANENT = 2  # write/read-back test failed: bits are stuck


# ---------------------------------------------------------------------------
# 3. SIMULATED TIMING MODEL (all values are estimates in milliseconds)
# ---------------------------------------------------------------------------

class Timing:
    CRC_CHECK_MS = 0.20        # read one block and compute its CRC32
    PATTERN_TEST_MS = 1.00     # write + read back 0xAA and 0x55 on one block
    BLOCK_COPY_MS = 2.00       # copy one block (read source + write destination)
    MAP_WRITE_MS = 1.50        # write the 3 fault-map copies
    BOOT_MS = 5.00             # reset + bootloader start-up
    CRASH_DETECT_MS = 50.00    # time until a watchdog notices a crashed program
    TELEMETRY_TICK_MS = 100.00 # one telemetry cycle ("heartbeat")


# ---------------------------------------------------------------------------
# 4. CRC32 HELPERS  (the "fingerprint")
# ---------------------------------------------------------------------------

def crc32(data):
    """Return the CRC32 fingerprint of some bytes as an unsigned 32-bit number."""
    return zlib.crc32(bytes(data)) & 0xFFFFFFFF


def seal(payload):
    """Pad a payload to PAYLOAD_SIZE and append its CRC32 -> a full block image."""
    payload = bytes(payload)
    if len(payload) > PAYLOAD_SIZE:
        raise ValueError("payload too large for one block")
    payload = payload + b"\xFF" * (PAYLOAD_SIZE - len(payload))
    return payload + crc32(payload).to_bytes(CRC_SIZE, "little")


def image_crc_ok(image):
    """True if the CRC32 stored at the end of a block image matches its content."""
    stored = int.from_bytes(image[PAYLOAD_SIZE:], "little")
    return crc32(image[:PAYLOAD_SIZE]) == stored


# ---------------------------------------------------------------------------
# 5. PHYSICAL MEMORY MODEL (with stuck-at faults)
# ---------------------------------------------------------------------------

class Memory:
    """
    The physical memory chip.

    For every byte we keep three things:
      cells[b][i]   the value currently stored
      stuck0[b][i]  bits that are frozen at 0 (a 1 in the mask = frozen)
      stuck1[b][i]  bits that are frozen at 1

    A READ returns:   (stored OR stuck1) AND NOT stuck0
    A WRITE stores:   (new value OR stuck1) AND NOT stuck0
    so frozen bits ignore whatever the program tries to write.
    """

    def __init__(self):
        self.cells = [bytearray([0xFF] * BLOCK_SIZE) for _ in range(NUM_BLOCKS)]
        self.stuck0 = [bytearray(BLOCK_SIZE) for _ in range(NUM_BLOCKS)]
        self.stuck1 = [bytearray(BLOCK_SIZE) for _ in range(NUM_BLOCKS)]
        self.reads = 0
        self.writes = 0

    @staticmethod
    def _check(block_id):
        if not 0 <= block_id < NUM_BLOCKS:
            raise IndexError("block_id must be between 0 and %d" % (NUM_BLOCKS - 1))

    def read_block(self, block_id):
        self._check(block_id)
        self.reads += 1
        out = bytearray(BLOCK_SIZE)
        for i in range(BLOCK_SIZE):
            v = self.cells[block_id][i]
            v |= self.stuck1[block_id][i]
            v &= ~self.stuck0[block_id][i] & 0xFF
            out[i] = v
        return bytes(out)

    def write_block(self, block_id, data):
        """Write a full block. Returns True only if a read-back equals what was written."""
        self._check(block_id)
        data = bytes(data)
        if len(data) != BLOCK_SIZE:
            raise ValueError("a block write must be exactly %d bytes" % BLOCK_SIZE)
        self.writes += 1
        for i in range(BLOCK_SIZE):
            v = data[i]
            v |= self.stuck1[block_id][i]
            v &= ~self.stuck0[block_id][i] & 0xFF
            self.cells[block_id][i] = v
        return self.read_block(block_id) == data

    # --- fault injection (the "damage" buttons of the demo) -----------------

    def inject_stuck_at(self, block_id, value, start=0, length=None):
        """
        Permanently freeze bits in a block at 0 (value=0) or 1 (value=1).
        By default the whole block is frozen. The damage stays forever.
        """
        self._check(block_id)
        if value not in (0, 1):
            raise ValueError("stuck-at value must be 0 or 1")
        if length is None:
            length = BLOCK_SIZE - start
        for i in range(start, min(BLOCK_SIZE, start + length)):
            if value == 0:
                self.stuck0[block_id][i] = 0xFF
                self.stuck1[block_id][i] = 0x00
                self.cells[block_id][i] = 0x00
            else:
                self.stuck1[block_id][i] = 0xFF
                self.stuck0[block_id][i] = 0x00
                self.cells[block_id][i] = 0xFF

    def inject_soft_error(self, block_id, offset=10, bit=0):
        """Flip one bit once. The cell is NOT frozen, so rewriting repairs it."""
        self._check(block_id)
        self.cells[block_id][offset] ^= (1 << bit)

    def has_stuck_bits(self, block_id):
        return any(self.stuck0[block_id]) or any(self.stuck1[block_id])

    def pattern_test(self, block_id):
        """
        Write/read-back test. Writes 0xAA to every byte and reads it back, then
        does the same with 0x55. Together the two patterns try to set every bit
        to both 0 and 1, so any frozen bit is exposed.

        WARNING: this overwrites the block's content, so the caller must restore
        the content afterwards from a backup if the block turns out healthy.
        Returns True if the block is writable (healthy cells), False if stuck.
        """
        for pattern in (PATTERN_A, PATTERN_B):
            self.write_block(block_id, bytes([pattern]) * BLOCK_SIZE)
            if self.read_block(block_id) != bytes([pattern]) * BLOCK_SIZE:
                return False
        return True


# ---------------------------------------------------------------------------
# 6. DATA STRUCTURES
# ---------------------------------------------------------------------------

@dataclass
class MemoryBlock:
    """One logical block ("locker") and what the firmware knows about it."""
    block_id: int
    start_addr: int
    size_bytes: int
    role: str
    owner: str = ""          # name of the task stored here ("" if none)


@dataclass
class RelocationEntry:
    """One row of the Relocation Table: where a task lives and how important it is."""
    task_id: int
    name: str
    priority: Priority
    active_block: int        # block the task currently runs from
    backup_block: int        # block holding the clean master copy
    home_block: int          # original block (for display)
    mode: Mode = Mode.NORMAL


@dataclass
class FaultMap:
    """The blacklist. Stored 3 times; each copy carries its own CRC32."""
    block_status: list = field(default_factory=lambda: [int(Status.HEALTHY)] * NUM_BLOCKS)
    fail_count: list = field(default_factory=lambda: [0] * NUM_BLOCKS)
    generation: int = 0      # increases every time the map is saved

    MAGIC = b"FM"

    def serialize(self, table):
        """Turn the fault map + relocation table into one sealed block image."""
        body = bytearray()
        body += self.MAGIC
        body.append(self.generation & 0xFF)
        body += bytes(self.block_status)
        body += bytes(min(255, c) for c in self.fail_count)
        body.append(len(table))
        for e in table:
            body += bytes([e.task_id, int(e.priority), e.active_block,
                           e.backup_block, e.home_block, int(e.mode)])
        return seal(body)

    @classmethod
    def deserialize(cls, image, task_names):
        """Rebuild (FaultMap, table) from a block image. Assumes CRC already checked."""
        if image[:2] != cls.MAGIC:
            raise ValueError("bad fault map magic")
        fm = cls()
        fm.generation = image[2]
        fm.block_status = list(image[3:3 + NUM_BLOCKS])
        fm.fail_count = list(image[3 + NUM_BLOCKS:3 + 2 * NUM_BLOCKS])
        pos = 3 + 2 * NUM_BLOCKS
        n = image[pos]
        pos += 1
        table = []
        for _ in range(n):
            tid, pr, act, bak, home, mode = image[pos:pos + 6]
            pos += 6
            table.append(RelocationEntry(tid, task_names.get(tid, "task%d" % tid),
                                         Priority(pr), act, bak, home, Mode(mode)))
        return fm, table


# ---------------------------------------------------------------------------
# 7. EVENT LOG (so the demo can print what happened, step by step)
# ---------------------------------------------------------------------------

@dataclass
class Event:
    time_ms: float
    step: str
    message: str


class Logger:
    def __init__(self, verbose=True):
        self.verbose = verbose
        self.events = []
        self.clock_ms = 0.0

    def log(self, step, message):
        self.events.append(Event(self.clock_ms, step, message))
        if self.verbose:
            print("  [%8.2f ms] %-9s %s" % (self.clock_ms, step, message))

    def advance(self, ms):
        self.clock_ms += ms


# ---------------------------------------------------------------------------
# 8. THE TASKS THAT RUN ON OUR "SPACECRAFT" NODE
# ---------------------------------------------------------------------------

TASK_DEFS = [
    # task_id, name, priority, active block, backup block
    (0, "TELEMETRY", Priority.CRITICAL, 4, 8),
    (1, "CONTROL", Priority.CRITICAL, 5, 9),
    (2, "SCIENCE_LOG", Priority.OPTIONAL, 6, 10),
    (3, "DIAGNOSTICS", Priority.OPTIONAL, 7, 11),
]
SPARE_BLOCKS = (12, 13, 14, 15)


def task_image(name):
    """The program bytes of a task (fake but recognisable content)."""
    text = ("CODE<%s>|" % name) * 8
    return seal(text.encode("ascii"))


def golden_image():
    return seal(b"GOLDEN-CORE|minimal safe-mode telemetry|" * 3)


# ---------------------------------------------------------------------------
# 9. STANDARD WATCHDOG (Scenario A - the thing that fails)
# ---------------------------------------------------------------------------

class StandardWatchdogSystem:
    """
    A normal system: boot, check the application, run. If the application block
    is corrupt the program crashes, the watchdog reboots it, and it crashes
    again on the same broken memory.
    """

    def __init__(self, memory, app_block=4, verbose=True, max_boots=6):
        self.mem = memory
        self.app_block = app_block
        self.log = Logger(verbose)
        self.max_boots = max_boots
        self.boots = 0
        self.crashes = 0
        self.telemetry_sent = 0
        self.telemetry_ticks = 0

    def run(self, ticks_before_fault, fault_injector, ticks_after_fault):
        total = ticks_before_fault + ticks_after_fault
        fault_done = False
        crashed = False
        for tick in range(total):
            if tick == ticks_before_fault and not fault_done:
                fault_injector(self.mem)
                fault_done = True
                self.log.log("INJECT", "Permanent stuck-at fault hits application block %d"
                             % self.app_block)
            self.telemetry_ticks += 1
            self.log.advance(Timing.TELEMETRY_TICK_MS)

            if crashed:
                # watchdog keeps rebooting; show a few attempts, then stop printing
                if self.boots < self.max_boots:
                    self._boot()
                continue

            self.log.advance(Timing.CRC_CHECK_MS)
            if image_crc_ok(self.mem.read_block(self.app_block)):
                self.telemetry_sent += 1
                if tick < ticks_before_fault or tick < ticks_before_fault + 1:
                    self.log.log("RUN", "Telemetry packet #%d sent (block %d OK)"
                                 % (self.telemetry_sent, self.app_block))
            else:
                self.crashes += 1
                crashed = True
                self.log.log("CRASH", "CRC mismatch in block %d -> program crashes"
                             % self.app_block)
                self._boot()
        if crashed:
            self.log.log("LOOP", "Still crash-looping after %d watchdog reboots. "
                         "A watchdog alone can NEVER escape this." % self.boots)
        return {
            "boots": self.boots,
            "crashes": self.crashes,
            "telemetry_uptime_pct": 100.0 * self.telemetry_sent / max(1, self.telemetry_ticks),
            "recovered": not crashed,
        }

    def _boot(self):
        self.boots += 1
        self.log.advance(Timing.CRASH_DETECT_MS + Timing.BOOT_MS)
        self.log.log("WATCHDOG", "Reboot #%d -> bootloader jumps to block %d again"
                     % (self.boots, self.app_block))
        self.log.advance(Timing.CRC_CHECK_MS)
        if not image_crc_ok(self.mem.read_block(self.app_block)):
            self.crashes += 1
            self.log.log("CRASH", "Block %d still broken -> crash again" % self.app_block)


# ---------------------------------------------------------------------------
# 10. THE SELF-HEALING ENGINE (Scenario B)
# ---------------------------------------------------------------------------

class SelfHealingEngine:
    """Bootloader + background scrubber that detects, isolates, relocates, recovers."""

    def __init__(self, memory=None, verbose=True):
        self.mem = memory if memory is not None else Memory()
        self.log = Logger(verbose)
        self.task_names = {t[0]: t[1] for t in TASK_DEFS}

        # logical block descriptors
        self.blocks = []
        for b in range(NUM_BLOCKS):
            if b in FAULT_MAP_BLOCKS:
                role = ROLE_FAULT_MAP
            elif b == GOLDEN_BLOCK:
                role = ROLE_GOLDEN
            elif b in SPARE_BLOCKS:
                role = ROLE_SPARE
            elif any(b == t[3] for t in TASK_DEFS):
                role = ROLE_ACTIVE
            else:
                role = ROLE_BACKUP
            self.blocks.append(MemoryBlock(b, b * BLOCK_SIZE, BLOCK_SIZE, role))

        self.table = [RelocationEntry(tid, name, pr, act, bak, act)
                      for tid, name, pr, act, bak in TASK_DEFS]
        for e in self.table:
            self.blocks[e.active_block].owner = e.name
            self.blocks[e.backup_block].owner = e.name + " (backup)"

        self.fmap = FaultMap()
        self.golden_block = GOLDEN_BLOCK
        self.golden_active = False
        self.system_failed = False
        self.soft_repairs = [0] * NUM_BLOCKS

        # statistics
        self.faults_survived = 0
        self.telemetry_sent = 0
        self.telemetry_ticks = 0
        self.safe_mode_ticks = 0
        self.recoveries = []       # list of dicts with detection/recovery times
        self.map_repairs = 0
        self.interrupt_next_relocation = False  # test hook: simulate power loss
        self.interrupt_pending = False
        self.reported_bad_maps = set()  # fault-map copies already reported as bad

        self._format_memory()

    # --- initial programming of the "flash" ---------------------------------

    def _format_memory(self):
        for e in self.table:
            img = task_image(e.name)
            self.mem.write_block(e.active_block, img)
            self.mem.write_block(e.backup_block, img)
        self.mem.write_block(self.golden_block, golden_image())
        self.save_fault_map()

    # --- fault map: 3 redundant copies + majority vote ------------------------

    def save_fault_map(self):
        """Write the fault map to every copy that is not blacklisted."""
        self.fmap.generation += 1
        image = self.fmap.serialize(self.table)
        self.log.advance(Timing.MAP_WRITE_MS)
        for b in FAULT_MAP_BLOCKS:
            if self.fmap.block_status[b] == Status.DEAD:
                continue
            self.mem.write_block(b, image)

    def load_fault_map(self):
        """
        Read the 3 copies. Copies whose own CRC32 is wrong are ignored.
        Each field is decided by MAJORITY VOTE of the good copies.
        Returns the number of copies that were corrupt.
        """
        good = []
        bad = []
        for b in FAULT_MAP_BLOCKS:
            self.log.advance(Timing.CRC_CHECK_MS)
            img = self.mem.read_block(b)
            if image_crc_ok(img) and img[:2] == FaultMap.MAGIC:
                good.append((b, img))
            else:
                bad.append(b)

        if not good:
            self.log.log("FAULTMAP", "All fault-map copies unreadable - keeping last known map")
            return len(bad)

        decoded = [FaultMap.deserialize(img, self.task_names) for _, img in good]

        # newest generation wins if copies disagree on generation (e.g. power loss mid-save)
        newest = max(fm.generation for fm, _ in decoded)
        decoded_newest = [(fm, tb) for fm, tb in decoded if fm.generation == newest] or decoded

        voted = FaultMap()
        voted.generation = newest
        for i in range(NUM_BLOCKS):
            voted.block_status[i] = self._majority([fm.block_status[i] for fm, _ in decoded_newest])
            voted.fail_count[i] = self._majority([fm.fail_count[i] for fm, _ in decoded_newest])

        # relocation table: take the one that the majority of newest copies agree on
        tables = [tb for _, tb in decoded_newest]
        best = tables[0]
        best_votes = 0
        for cand in tables:
            key = [(e.active_block, e.backup_block, int(e.mode)) for e in cand]
            votes = sum(1 for t in tables
                        if [(e.active_block, e.backup_block, int(e.mode)) for e in t] == key)
            if votes > best_votes:
                best, best_votes = cand, votes
        self.fmap = voted
        if best:
            self.table = best

        # repair copies that are corrupt but still writable
        for b in bad:
            if voted.block_status[b] == Status.DEAD:
                continue
            self.log.advance(Timing.PATTERN_TEST_MS)
            if self.mem.pattern_test(b):
                self.mem.write_block(b, voted.serialize(self.table))
                self.map_repairs += 1
                self.log.log("FAULTMAP", "Copy in block %d was corrupt (soft) -> rewritten from majority"
                             % b)
            else:
                voted.block_status[b] = Status.DEAD
                voted.fail_count[b] += 1
                self.log.log("FAULTMAP", "Copy in block %d is permanently stuck -> blacklisted" % b)
                self.save_fault_map()
        newly_bad = [b for b in bad if b not in self.reported_bad_maps]
        if newly_bad and len(good) >= 1:
            self.log.log("FAULTMAP", "%d of 3 copies bad; majority of %d good copies used"
                         % (len(bad), len(good)))
        self.reported_bad_maps = set(bad)
        return len(bad)

    @staticmethod
    def _majority(values):
        counts = {}
        for v in values:
            counts[v] = counts.get(v, 0) + 1
        # most common; on a tie choose the more cautious (higher) status
        return sorted(counts.items(), key=lambda kv: (kv[1], kv[0]))[-1][0]

    # --- helpers --------------------------------------------------------------

    def is_dead(self, b):
        return self.fmap.block_status[b] == Status.DEAD

    def healthy_spares(self):
        return [b.block_id for b in self.blocks
                if b.role == ROLE_SPARE and not self.is_dead(b.block_id)]

    def find_clean_source(self, entry):
        """Find a healthy copy of the task image: its backup, or its active block."""
        for b in (entry.backup_block, entry.active_block):
            if b is None or b < 0 or self.is_dead(b):
                continue
            self.log.advance(Timing.CRC_CHECK_MS)
            img = self.mem.read_block(b)
            if image_crc_ok(img):
                return b, img
        return None, None

    def mark_dead(self, b, reason):
        self.fmap.block_status[b] = Status.DEAD
        self.fmap.fail_count[b] += 1
        self.log.log("ISOLATE", "Block %d marked DEAD in fault map (%s)" % (b, reason))

    # --- diagnosis --------------------------------------------------------------

    def diagnose(self, b, restore_image=None):
        """
        A block failed its CRC. Decide whether the fault is SOFT or PERMANENT
        with the write/read-back pattern test. If the cells are fine and a
        clean image is given, restore it.
        """
        self.log.advance(Timing.PATTERN_TEST_MS)
        writable = self.mem.pattern_test(b)
        if not writable:
            return FaultKind.PERMANENT
        self.fmap.fail_count[b] += 1
        if restore_image is not None:
            self.log.advance(Timing.BLOCK_COPY_MS)
            self.mem.write_block(b, restore_image)
        if self.fmap.fail_count[b] >= SOFT_RETRY_LIMIT and \
                self.fmap.block_status[b] == Status.HEALTHY:
            self.fmap.block_status[b] = Status.SUSPECT
            self.log.log("ISOLATE", "Block %d had repeated soft errors -> marked SUSPECT" % b)
        return FaultKind.SOFT

    # --- relocation: atomic write -> verify -> switch ----------------------------

    def try_copy_to(self, dest, image):
        """Write image to dest and verify. If verify fails, diagnose dest."""
        self.log.advance(Timing.BLOCK_COPY_MS)
        self.mem.write_block(dest, image)
        readback = self.mem.read_block(dest)
        if readback == image and image_crc_ok(readback):
            return True
        self.log.log("VERIFY", "Spare block %d failed verification after write" % dest)
        kind = self.diagnose(dest)
        if kind == FaultKind.PERMANENT:
            self.mark_dead(dest, "failed write/read-back during relocation")
        return False

    def relocate_task(self, entry):
        """
        Move a task to a healthy spare. Returns True on success.
        ATOMIC RULE: the Relocation Table is only changed AFTER the new copy
        has been written and verified. If power is lost before the switch, the
        table still points to the old block and recovery simply runs again.
        """
        src, image = self.find_clean_source(entry)
        if image is None:
            self.log.log("RELOCATE", "No clean copy of %s exists anywhere" % entry.name)
            return False

        for spare in self.healthy_spares():
            self.log.log("RELOCATE", "%s: trying spare block %d (clean source: block %d)"
                         % (entry.name, spare, src))
            if not self.try_copy_to(spare, image):
                self.log.log("RELOCATE", "Spare %d rejected, trying next spare (anti-bricking)" % spare)
                continue

            if self.interrupt_next_relocation:
                self.interrupt_next_relocation = False
                self.interrupt_pending = True
                self.log.log("POWER", "Power lost AFTER verify but BEFORE switch -> "
                             "table unchanged, will retry on reboot")
                return False

            # ---- commit point (the "switch") ----
            old = entry.active_block
            entry.active_block = spare
            entry.mode = Mode.RELOCATED
            self.blocks[spare].role = ROLE_ACTIVE
            self.blocks[spare].owner = entry.name
            if old != spare:
                self.blocks[old].role = ROLE_SPARE if not self.is_dead(old) else self.blocks[old].role
                self.blocks[old].owner = ""
            self.log.log("SWITCH", "%s now runs from block %d (was block %d), CRC verified"
                         % (entry.name, spare, old))

            # keep redundancy: make sure a clean backup still exists
            self.refresh_backup(entry, image)
            self.save_fault_map()
            return True
        return False

    def refresh_backup(self, entry, image):
        b = entry.backup_block
        if b >= 0 and not self.is_dead(b):
            self.log.advance(Timing.CRC_CHECK_MS)
            if self.mem.read_block(b) == image:
                return
        for spare in self.healthy_spares():
            if self.try_copy_to(spare, image):
                entry.backup_block = spare
                self.blocks[spare].role = ROLE_BACKUP
                self.blocks[spare].owner = entry.name + " (backup)"
                self.log.log("BACKUP", "New clean backup of %s stored in block %d"
                             % (entry.name, spare))
                return
        self.log.log("BACKUP", "No room for a new backup of %s (running without backup)" % entry.name)

    # --- graceful degradation ---------------------------------------------------

    def shed_optional_task(self):
        """Switch off one OPTIONAL task and free its healthy blocks as spares."""
        optional = [e for e in self.table
                    if e.priority == Priority.OPTIONAL and e.mode != Mode.SHED]
        if not optional:
            return False
        victim = optional[-1]
        victim.mode = Mode.SHED
        freed = []
        # Blocks that other living tasks still use must never be freed.
        in_use = set()
        for e in self.table:
            if e is not victim and e.mode not in (Mode.SHED, Mode.LOST):
                in_use.update([e.active_block, e.backup_block])
        for b in (victim.active_block, victim.backup_block):
            if (b >= 0 and not self.is_dead(b) and b not in FAULT_MAP_BLOCKS
                    and b != self.golden_block and b not in in_use):
                self.blocks[b].role = ROLE_SPARE
                self.blocks[b].owner = ""
                freed.append(b)
        self.log.log("DEGRADE", "Shed OPTIONAL task %s -> freed blocks %s as spares"
                     % (victim.name, freed))
        self.save_fault_map()
        return True

    def enter_golden_core(self):
        if self.golden_active:
            return
        # make sure the golden core itself is intact; relocate it if needed
        self.log.advance(Timing.CRC_CHECK_MS)
        if not image_crc_ok(self.mem.read_block(self.golden_block)):
            self.log.log("DETECT", "Golden core block %d is damaged" % self.golden_block)
            kind = self.diagnose(self.golden_block, golden_image())
            if kind == FaultKind.PERMANENT:
                self.mark_dead(self.golden_block, "golden core stuck")
                moved = False
                for spare in self.healthy_spares():
                    if self.try_copy_to(spare, golden_image()):
                        self.golden_block = spare
                        self.blocks[spare].role = ROLE_GOLDEN
                        moved = True
                        self.log.log("SWITCH", "Golden core relocated to block %d" % spare)
                        break
                if not moved:
                    self.system_failed = True
                    self.log.log("FAIL", "Golden core lost and no spare left")
                    return
        self.golden_active = True
        self.log.log("SAFE", "Entering GOLDEN CORE safe mode: minimal telemetry only")

    # --- the healing check (scrub) ------------------------------------------------

    def scrub(self):
        """
        Check every running task. Detect -> isolate -> relocate -> recover.
        Returns a list of recovery records created during this scrub.
        """
        records = []
        self.load_fault_map()

        for entry in self.table:
            if entry.mode in (Mode.SHED, Mode.LOST):
                continue
            b = entry.active_block
            t_check_start = self.log.clock_ms
            self.log.advance(Timing.CRC_CHECK_MS)
            active_ok = image_crc_ok(self.mem.read_block(b)) and not self.is_dead(b)

            # also look at the backup (redundancy check)
            backup_bad = False
            if entry.backup_block >= 0 and not self.is_dead(entry.backup_block):
                self.log.advance(Timing.CRC_CHECK_MS)
                backup_bad = not image_crc_ok(self.mem.read_block(entry.backup_block))

            if active_ok and not backup_bad:
                continue

            t_detect_start = t_check_start  # detection time starts when the check starts

            if not active_ok:
                self.log.log("DETECT", "CRC32 mismatch in block %d (active %s)" % (b, entry.name))
                _, clean = self.find_clean_source(entry)
                kind = self.diagnose(b, clean if clean is not None else None)
                t_detected = self.log.clock_ms
                if kind == FaultKind.SOFT:
                    self.soft_repairs[b] += 1
                    self.log.log("REPAIR", "Block %d writable -> SOFT error, rewritten from clean copy" % b)
                    if image_crc_ok(self.mem.read_block(b)):
                        self.save_fault_map()
                        records.append(self._record(entry.name, b, "soft-repair",
                                                    t_detected - t_detect_start,
                                                    self.log.clock_ms - t_detected))
                        continue
                self.mark_dead(b, "stuck-at fault confirmed by 0xAA/0x55 test")
                ok = self.relocate_task(entry)
                while not ok and not self.interrupt_pending and self.shed_optional_task():
                    ok = self.relocate_task(entry)
                if ok:
                    self.faults_survived += 1
                    action = "relocated"
                elif self.interrupt_pending:
                    # Power was lost before the switch: nothing is committed.
                    # The next boot/scrub will simply try the relocation again.
                    self.interrupt_pending = False
                    action = "interrupted-retry-later"
                else:
                    if entry.priority == Priority.CRITICAL:
                        entry.mode = Mode.LOST
                        if entry.task_id == 0:
                            # Telemetry itself cannot be restored -> golden core
                            self.enter_golden_core()
                            action = "golden-core"
                        else:
                            if self.golden_active:
                                self.log.log("DEGRADE", "CRITICAL task %s lost; Golden Core keeps "
                                             "minimal telemetry alive" % entry.name)
                            else:
                                self.log.log("DEGRADE", "CRITICAL task %s lost, but TELEMETRY still "
                                             "runs -> degraded mode" % entry.name)
                            action = "lost-degraded"
                    else:
                        entry.mode = Mode.SHED
                        action = "shed"
                    self.faults_survived += 1
                self.save_fault_map()
                records.append(self._record(entry.name, b, action,
                                            t_detected - t_detect_start,
                                            self.log.clock_ms - t_detected))
            elif backup_bad:
                bb = entry.backup_block
                self.log.log("DETECT", "CRC32 mismatch in block %d (backup of %s)" % (bb, entry.name))
                img = self.mem.read_block(entry.active_block)
                kind = self.diagnose(bb, img)
                t_detected = self.log.clock_ms
                if kind == FaultKind.PERMANENT:
                    self.mark_dead(bb, "stuck-at fault in backup")
                    entry.backup_block = -1
                    self.refresh_backup(entry, img)
                else:
                    self.log.log("REPAIR", "Backup block %d SOFT error -> rewritten" % bb)
                self.faults_survived += 1
                self.save_fault_map()
                records.append(self._record(entry.name + " backup", bb,
                                            "backup-restored" if kind == FaultKind.SOFT else "backup-moved",
                                            t_detected - t_detect_start,
                                            self.log.clock_ms - t_detected))
        self.recoveries.extend(records)
        return records

    def _record(self, task, block, action, detect_ms, recover_ms):
        return {"task": task, "block": block, "action": action,
                "detection_ms": detect_ms, "recovery_ms": recover_ms}

    # --- running ----------------------------------------------------------------

    def boot(self):
        self.log.advance(Timing.BOOT_MS)
        self.log.log("BOOT", "Reset -> bootloader starts -> loading fault map (3 copies)")
        self.load_fault_map()
        self.scrub()
        self.log.log("BOOT", "Boot checks done. Mode: %s" % self.mode_name())

    def mode_name(self):
        if self.system_failed:
            return "FAILED"
        if self.golden_active:
            return "GOLDEN CORE SAFE MODE"
        if any(e.mode == Mode.SHED for e in self.table):
            return "DEGRADED (optional tasks shed)"
        if any(e.mode == Mode.RELOCATED for e in self.table):
            return "NORMAL (some tasks relocated)"
        return "NORMAL"

    def telemetry_ok(self):
        """Can the node send telemetry right now?"""
        if self.system_failed:
            return False
        if self.golden_active:
            self.log.advance(Timing.CRC_CHECK_MS)
            return image_crc_ok(self.mem.read_block(self.golden_block))
        tele = self.table[0]
        if tele.mode == Mode.LOST:
            return False
        return image_crc_ok(self.mem.read_block(tele.active_block))

    def tick(self):
        """One telemetry cycle: scrub memory, then send telemetry if possible."""
        self.telemetry_ticks += 1
        self.log.advance(Timing.TELEMETRY_TICK_MS)
        self.scrub()
        if self.telemetry_ok():
            self.telemetry_sent += 1
            if self.golden_active:
                self.safe_mode_ticks += 1
            return True
        return False

    def uptime_pct(self):
        return 100.0 * self.telemetry_sent / max(1, self.telemetry_ticks)

    def dead_blocks(self):
        return [b for b in range(NUM_BLOCKS) if self.is_dead(b)]


# ---------------------------------------------------------------------------
# 11. DEMO
# ---------------------------------------------------------------------------

def banner(title):
    print()
    print("=" * 78)
    print(title)
    print("=" * 78)


def print_memory_map(engine):
    names = {int(Status.HEALTHY): "HEALTHY", int(Status.SUSPECT): "SUSPECT", int(Status.DEAD): "DEAD"}
    print("  Block | Role      | Owner                  | Status")
    print("  ------+-----------+------------------------+--------")
    for b in engine.blocks:
        status = names[engine.fmap.block_status[b.block_id]]
        if status != "DEAD" and engine.mem.has_stuck_bits(b.block_id):
            status = "DEAD (physically stuck, not referenced again)"
        print("  %5d | %-9s | %-22s | %s" % (b.block_id, b.role, b.owner or "-", status))


def scenario_a():
    banner("SCENARIO A: Standard watchdog + permanent stuck-at fault")
    mem = Memory()
    mem.write_block(4, task_image("TELEMETRY"))
    wd = StandardWatchdogSystem(mem, app_block=4, verbose=True, max_boots=6)
    res = wd.run(ticks_before_fault=3,
                 fault_injector=lambda m: m.inject_stuck_at(4, 0),
                 ticks_after_fault=10)
    print("\n  Result: %d crashes, watchdog rebooted into the same broken block every time."
          % res["crashes"])
    print("  Telemetry uptime: %.1f %%" % res["telemetry_uptime_pct"])
    return res


def run_phase(engine, label, ticks, injector=None):
    print("\n  --- %s ---" % label)
    if injector:
        injector(engine.mem)
    start_records = len(engine.recoveries)
    ok_before = engine.telemetry_sent
    ticks_before = engine.telemetry_ticks
    for _ in range(ticks):
        engine.tick()
    new = engine.recoveries[start_records:]
    sent = engine.telemetry_sent - ok_before
    total = engine.telemetry_ticks - ticks_before
    return new, sent, 100.0 * sent / max(1, total)


def scenario_b():
    banner("SCENARIO B: Self-healing engine under growing permanent damage")
    eng = SelfHealingEngine(verbose=True)
    eng.boot()
    phases = []

    phases.append(("Healthy start",) + run_phase(eng, "Healthy start (3 ticks)", 3))

    phases.append(("Soft error in block 5",) + run_phase(
        eng, "Soft error: one bit flipped in CONTROL block 5 (cell not damaged)", 2,
        lambda m: m.inject_soft_error(5, offset=12, bit=3)))

    phases.append(("1-block failure (block 4)",) + run_phase(
        eng, "1-BLOCK FAILURE: permanent stuck-at-0 on TELEMETRY block 4", 3,
        lambda m: m.inject_stuck_at(4, 0)))

    phases.append(("2-block failure (blocks 9 and 1)",) + run_phase(
        eng, "2-BLOCK FAILURE: stuck-at-1 on CONTROL backup block 9 + stuck-at-0 on fault-map copy block 1", 3,
        lambda m: (m.inject_stuck_at(9, 1), m.inject_stuck_at(1, 0))))

    def bad_spare_then_control(m):
        first_spare = eng.healthy_spares()[0]
        m.inject_stuck_at(first_spare, 0)          # a spare that LOOKS free but is broken
        m.inject_stuck_at(eng.table[1].active_block, 0)  # CONTROL's active block
        eng.log.log("INJECT", "Stuck-at-0 on spare block %d (hidden) and on CONTROL block %d"
                    % (first_spare, eng.table[1].active_block))

    phases.append(("Bad spare during relocation",) + run_phase(
        eng, "ANTI-BRICKING: CONTROL block fails, and the first spare it tries is secretly stuck too", 3,
        bad_spare_then_control))

    def multi_block(m):
        spares = eng.healthy_spares()
        for b in spares:
            m.inject_stuck_at(b, 1)
        tele = eng.table[0].active_block
        ctrl_backup = eng.table[1].backup_block
        m.inject_stuck_at(tele, 0)
        m.inject_stuck_at(ctrl_backup, 1)
        eng.log.log("INJECT", "No healthy spare left. Stuck-at-0 on TELEMETRY block %d and "
                    "stuck-at-1 on CONTROL backup block %d" % (tele, ctrl_backup))

    phases.append(("Multi-block failure -> shedding",) + run_phase(
        eng, "MULTI-BLOCK FAILURE: no spare left, so OPTIONAL tasks are shed to save TELEMETRY", 3,
        multi_block))

    def wipe_to_golden(m):
        killed = []
        for b in range(4, NUM_BLOCKS):
            if b != eng.golden_block and not m.has_stuck_bits(b):
                m.inject_stuck_at(b, 0)
                killed.append(b)
        eng.log.log("INJECT", "Stuck-at-0 on every remaining task/backup/spare block %s (golden core spared)"
                    % killed)

    phases.append(("Heavy damage -> Golden Core",) + run_phase(
        eng, "HEAVY DAMAGE: no healthy copy of TELEMETRY left -> GOLDEN CORE safe mode", 3,
        wipe_to_golden))

    print("\n  Final memory map:")
    print_memory_map(eng)
    print("\n  Final mode: %s" % eng.mode_name())
    print("  Relocation table:")
    for e in eng.table:
        print("    task %-12s priority=%-8s active=%-2d backup=%-2d mode=%s"
              % (e.name, e.priority.name, e.active_block, e.backup_block, e.mode.name))
    return eng, phases


def kpi_table(wd_res, eng, phases):
    banner("SUMMARY KPI TABLE (simulated timing model, not hardware measurements)")
    print("  %-40s | %-12s | %-12s | %-10s | %s"
          % ("Scenario / phase", "Detect (ms)", "Recover (ms)", "Uptime %", "Faults handled"))
    print("  " + "-" * 40 + "-+-" + "-" * 12 + "-+-" + "-" * 12 + "-+-" + "-" * 10 + "-+-" + "-" * 14)
    print("  %-40s | %-12s | %-12s | %-10.1f | %s"
          % ("A: Standard watchdog, 1 permanent fault", "n/a", "never",
             wd_res["telemetry_uptime_pct"], "0"))
    rows = []
    for name, records, _, up in phases:
        if records:
            det = max(r["detection_ms"] for r in records)
            rec = sum(r["recovery_ms"] for r in records)
            handled = len(records)
        else:
            det, rec, handled = 0.0, 0.0, 0
        rows.append((name, det, rec, handled))
        print("  %-40s | %-12.2f | %-12.2f | %-10.1f | %d"
              % ("B: " + name, det, rec, up, handled))
    print("  " + "-" * 96)
    print("  B overall telemetry uptime: %.1f %%  (of which Golden Core safe-mode ticks: %d)"
          % (eng.uptime_pct(), eng.safe_mode_ticks))
    print("  B permanent/soft faults handled: %d" % eng.faults_survived)
    print("  B dead blocks blacklisted: %s" % eng.dead_blocks())
    print("  B fault-map copies repaired: %d" % eng.map_repairs)
    print("  Power: not simulated - must be measured on the ESP32 prototype (budget <= 2 W).")
    return rows


def main():
    print("AegisMem Self-Healing Embedded Memory Simulator")
    print("16 blocks x %d bytes | CRC32 via zlib | fault map in 3 copies" % BLOCK_SIZE)
    wd = scenario_a()
    eng, phases = scenario_b()
    kpi_table(wd, eng, phases)
    print("\nDone.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
