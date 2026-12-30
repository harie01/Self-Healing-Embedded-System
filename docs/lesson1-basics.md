# Lesson 1: The Basics Behind EC-02 (Self-Healing Memory)

Welcome, Harie! This lesson starts from zero. Read it slowly, and run the
simulator (`python simulator/self_healing_sim.py`) whenever a section suggests it.
Every new word is explained the first time it appears.

---

## 1. What is a microcontroller?

A **microcontroller (MCU)** is a tiny computer on a single chip. It has a
processor (the part that follows instructions), memory (the part that stores
instructions and data) and pins to talk to sensors and other devices. The
**ESP32** is a popular, cheap microcontroller with Wi-Fi and Bluetooth built in.

Embedded systems such as satellites, subsea sensors and weather stations use
microcontrollers, and they often work for years where nobody can repair them.

---

## 2. How a microcontroller boots up

**Booting** means starting up after power is switched on or after a reset.

1. **Reset vector.** When the chip powers on, the processor does not know what
   to do yet. The *reset vector* is a fixed memory address that tells it where
   the very first instruction is. Think of it as "always open the book at page 1".
2. **Bootloader.** The first program that runs is the **bootloader**, a small
   startup program. Its job is to decide *which* main program to start, and to
   check that the program is valid before jumping to it.
3. **Application.** The bootloader hands control to the **application**, the
   main program that does the real work (reading sensors, sending telemetry).

Why this matters for EC-02: if the bootloader checks the application *before*
running it, it can notice a broken memory block and choose a healthy copy
instead. That is exactly where our self-healing logic lives.

```
Power on / Reset --> Reset vector --> Bootloader (checks memory) --> Application
```

---

## 3. Flash vs RAM

A microcontroller has two main kinds of memory:

| | **Flash** | **RAM** |
|---|---|---|
| Keeps data when power is off? | Yes (non-volatile) | No (volatile) |
| Used for | The program itself and saved settings | Temporary working data while running |
| Everyday comparison | A notebook written in pen | A whiteboard |
| Typical problem | Wear after many erase/write cycles, damage from radiation | Bit flips from radiation or electrical noise |

A **memory address** is simply the number of a location in memory, like a house
number on a street. We split memory into fixed-size **blocks** (also called
pages or sectors), like numbered lockers. In our simulator there are **16
blocks of 256 bytes** each. Splitting memory into blocks means one broken area
can be cut off without throwing away the whole chip.

---

## 4. Soft errors vs permanent stuck-at faults

Memory stores bits, each either 0 or 1. Two very different things can go wrong:

- **Soft error (temporary bit flip).** Something, often a radiation particle,
  flips a bit from 0 to 1 or from 1 to 0. The memory cell itself is **not
  damaged**. If we write the correct value again, it stays correct. A rewrite
  fixes it.
- **Permanent stuck-at fault.** The cell is physically damaged and frozen at 0
  (**stuck-at-0**) or at 1 (**stuck-at-1**). No matter what you write, reading
  gives the frozen value. Rebooting does **not** help. This is caused by years
  of radiation, heat swings and silicon wear.

EC-02 is about the **permanent** kind.

**How can the firmware tell them apart?** With a **write/read-back pattern test**:

1. Write `0xAA` (binary `10101010`) to every byte of the block and read it back.
2. Write `0x55` (binary `01010101`) to every byte and read it back.

Together these two patterns try to set every bit to both 0 and 1. If what comes
back is exactly what was written, the cells still work, so the earlier problem
was a soft error. If some bits come back wrong, they are stuck, and the fault
is permanent. (The test overwrites the block, so the correct content is restored
afterwards from a backup copy.)

Try it: in Scenario B of the simulator, a soft error in block 5 is repaired in
place, while stuck-at faults get blacklisted.

---

## 5. Why a normal watchdog gets trapped in a crash loop

A **watchdog timer** is a countdown timer. The program must regularly "kick" it
(reset the countdown). If the program crashes or freezes, it stops kicking, the
timer reaches zero, and the watchdog **reboots** the chip. This works well for
temporary problems.

But with a permanent fault:

1. The program reads broken instructions or data from the damaged block and crashes.
2. The watchdog reboots the chip.
3. The bootloader starts the **same** program from the **same** broken block.
4. It crashes again. Go back to step 2, forever.

This is called a **crash-reboot loop** (or boot loop). The EC-02 statement says
it directly: "Ordinary watchdog timers just reboot the processor right back
into the exact same broken memory addresses, repeating the crash forever."

See it yourself: **Scenario A** in the simulator.

---

## 6. CRC32: a fingerprint for a block of memory

A **CRC** (Cyclic Redundancy Check) is a number calculated from a block of
bytes. **CRC32** gives a 32-bit number. The same bytes always give the same
number, but changing even one bit almost always changes the number completely.

How we use it:

1. When a block is written and known to be healthy, we calculate its CRC32 and
   **store it** with the block (in the simulator, in the last 4 bytes).
2. Later, we calculate the CRC32 again from what we read.
3. If the new value equals the stored value, the block is intact. If not, the
   block is **corrupted**.

In Python, `zlib.crc32(data)` calculates it. In the simulator, see the
`crc32()`, `seal()` and `image_crc_ok()` functions.

A CRC tells us *that* something is wrong, but not *why*. That is why the
write/read-back test from section 4 comes next, to decide soft vs permanent.

---

## 7. The Fault Map (blacklist), kept in redundant copies

The **Fault Map** is a small table that records the health of every block:

- `HEALTHY`: passed its checks
- `SUSPECT`: had repeated soft errors, still usable but watched
- `DEAD`: permanently stuck, blacklisted, never used again

Once a block is marked DEAD, the bootloader and the tasks never read from it or
write to it again.

**Problem:** what if the fault map itself is stored in a block that gets
damaged? Then the system would lose its blacklist. **Solution:** keep **three
copies** of the fault map in three different blocks, and give each copy its own
CRC32. When reading:

1. Ignore any copy whose CRC32 is wrong.
2. Decide each entry by **majority vote** of the good copies (2 out of 3 win).
3. If a bad copy is still writable (soft error), rewrite it from the majority.
   If it is stuck, blacklist it.

This way the blacklist is not a single point of failure.

---

## 8. Relocation, done safely: write, verify, switch

**Relocation** means moving a task from a dead block to a healthy spare block.
Each task has a row in the **Relocation Table** that says where it currently
runs (`active_block`), where its clean backup copy is (`backup_block`), and how
important it is (`priority`).

The danger: if power fails in the middle of moving, we could end up with a
half-written copy and no working program. That would **brick** the node (make it
permanently unusable). So we use an **atomic** update, meaning it either
completes fully or does not happen at all:

1. **Write** the clean backup copy of the task into a healthy spare block.
2. **Verify** the spare: read it back and check that it matches and its CRC32 is
   correct. If the spare is also bad, blacklist it and try the next spare.
3. **Switch** only now: update `active_block` in the Relocation Table to the new
   block, and save the table.

If power is lost before step 3, the table still points to the old block, and on
the next boot the system simply detects the problem again and retries. The node
is never left pointing at a half-written block. The test
`test_relocation_is_atomic_when_interrupted_before_switch` checks this.

---

## 9. Graceful degradation and fail-closed operation

If damage keeps growing, healthy spare blocks run out. The controller does not invent data or
map an application task onto the reserved Golden reference block:

1. Shed optional tasks first. Their blocks can be reclaimed only after the shed decision is
   durably committed to the FRAM journal.
2. Continue verified relocation while a healthy spare and verified backup exist.
3. If critical data has no verified replacement, mark the task TASK_FAILED_CLOSED and the
   controller SYS_FAIL_CLOSED. The task stops serving data while telemetry remains available
   for diagnosis.

The MCU Golden Core section is currently an 80-byte CRC-checked integrity anchor, not an
executable emergency program or independent recovery bootloader. The external NOR Golden
sector is a repairable reference cache, not application task data. Do not describe it as a
fallback application image.

---

## 10. The four self-healing steps, all together

| Step | What happens | Data structure used |
|---|---|---|
| **1. Detect** | Recompute CRC32 of each block and compare with the stored value | Memory block + stored CRC32 |
| **2. Isolate** | Run the 0xAA/0x55 test; if permanent, mark the block DEAD | Fault Map (3 copies) |
| **3. Relocate** | Copy clean backup to a healthy spare, verify, then switch | Relocation Table |
| **4. Recover** | Continue telemetry; shed optional tasks or fail closed if critical data is unrecoverable | Relocation Table + FRAM journal |

---

## 11. Check yourself

1. What is the difference between the reset vector and the bootloader?
2. Which memory keeps its contents when power is off: Flash or RAM?
3. Why does rewriting fix a soft error but not a stuck-at fault?
4. Why does a watchdog alone fail against a permanent fault?
5. What does a CRC32 mismatch tell you, and what does it *not* tell you?
6. Why do we keep three copies of the fault map?
7. Why must the Relocation Table be updated only *after* the new copy is verified?

Next: open `simulator/self_healing_sim.py`, read the comments from top to bottom,
and match each function to one of the four steps above.
