# Compiler stack-analysis evidence

Compiler: xPack ARM GNU GCC 15.2.1; target Cortex-M4 / STM32L432KC.

- .su function stack records: 15 translation units.
- .ci compiler call-graph files: 15 translation units.
- Indirect-call placeholder occurrences: 93.
- Largest individual frame: 1,064 bytes (write_and_verify_block).
- Stack reservation: 8,192 bytes MSP.

The .ci graphs are compiler-generated static call graphs. They explicitly contain indirect-call placeholders for callback/function-pointer dispatch. Until those dispatch targets, interrupt nesting and all call paths are bounded, do not present a complete worst-case stack bound. Runtime watermark remains unmeasured because no target MCU was connected.
