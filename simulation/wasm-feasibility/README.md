# AegisMem WebAssembly feasibility proof

This directory contains a reproducible feasibility experiment. It compiles the repository's existing C engine into WebAssembly and compares its execution with a native build of the same C sources.

## What this proves

- The current C engine sources compile to `wasm32` using the freestanding build and the small C-library shim in this directory.
- The same engine sources compile natively with GCC for a reference run.
- The wrapper drives the engine through initialization, fault injection and engine ticks.
- The deterministic ten-fault scenario produces identical native and WASM text output.
- The same WASM module has been executed in Microsoft Edge headless through localhost HTTP, and its output matched the native reference.

This is a feasibility result for the real C algorithm. It is not a full interactive dashboard or a complete browser simulator yet.

## Verified local environment

- clang: 23.1.8, target `wasm32`
- LLD: 23.1.8
- Node.js: v24.22.3
- Microsoft Edge headless: browser smoke test passed
- Native reference compiler: MSYS2 UCRT64 GCC

Tool paths in the PowerShell scripts currently assume the MSYS2 UCRT64 installation at `C:\msys64\ucrt64\bin` and Node.js at `C:\Program Files\nodejs\node.exe`.

## Run the native/WASM parity test

From the repository root:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\simulation\wasm-feasibility\build_and_verify.ps1
```

The script:
1. Compiles the four engine C source files for wasm32.
2. Compiles the freestanding library shim and narrow wrapper.
3. Links `build\aegismem.wasm`.
4. Builds a native executable from the same engine sources and wrapper.
5. Runs the same deterministic ten-fault scenario in native and Node.js WASM.
6. Compares the complete output and exits nonzero on a mismatch or failed tool invocation.

## Run the actual browser test

After the parity test:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\simulation\wasm-feasibility\verify_browser.ps1
```

This starts a temporary localhost HTTP server and runs Microsoft Edge headless. The browser fetches the WASM module, executes the C engine, runs the same ten-fault scenario and compares its output with `native_output.txt`.

The browser test uses a temporary profile and stops its local HTTP server when finished.

## Current engine facts used by this experiment

The C headers define 16 logical blocks. Each block has 32 64-bit payload words (256 bytes). The simulated physical record includes the payload, per-word SECDED ECC and a CRC32C value; the record structure is larger than the payload alone.

The wrapper currently exposes only a small test API: initialize, tick, inject stuck-at fault, query system state, query one task's mode and active block, and query telemetry liveness. It does not yet expose the complete memory map, block contents, ECC/CRC details, journal copies or event stream to a browser UI.

## Limitations — do not overclaim

- This is not yet a shareable hosted simulation website.
- The browser test is a headless local Edge test, not a test across all browsers.
- The WASM wrapper is a feasibility/test interface, not a stable public API.
- The scenario is deterministic and exercises one fault sequence; it is not exhaustive verification.
- The test does not yet serialize the full 16-block array or all engine state to the browser.
- The Python simulator is a separate implementation, not a binding to the C engine.
- This is not STM32L432KC firmware emulation, Renode validation, KiCad SPICE simulation or physical hardware-in-the-loop testing.
- It does not validate the physical PCB or external NOR/FRAM electrical behaviour.

## Next engineering steps

1. Define a versioned state/event ABI around the C engine, with bounds-checked queries and structured snapshots.
2. Export actual block allocation, block state, fault-map replicas, CRC/ECC status, recovery/relocation events and metrics.
3. Add deterministic scenarios and invariant checks that compare snapshots with native reference output.
4. Build the browser UI against that ABI, keeping all displayed values sourced from WASM.
5. Add automated browser tests and CI artifacts.
6. Separately investigate exact STM32L432KC virtual-platform support and circuit-level SPICE models.
