# Historical Simulation Snapshot — Not Current Validation

This file is retained as a historical artifact from the pre-cold-boot implementation.

**Do not cite its percentages, latency values, FRAM footprint or plots as current results.** The data predates the external-NVM cold-boot path, the six-slot journal validation changes and the corrected replica-corruption experiment. Its journal footprint also reports three copies; the current C journal allocates three replicas with two alternating slots each.

The current experiment runner is `experiments/run_experiments.py`. It regenerates the CSV, JSON, plots and this summary from the compiled C99 library. The runner has been updated to:
- reconstruct the controller with `aegis_ffi_cold_boot()` after injected power cuts;
- corrupt one representative initialized slot per replica (slot IDs 0, 2 and 4);
- report the six-slot FRAM footprint;
- label timing as illustrative model estimates rather than physical measurements.

**Latest execution status:** the updated runner and C changes have not been executed. No new benchmark percentages are claimed. Run `./build.sh`, then `python experiments/run_experiments.py` only after the strict C suite and sanitizers pass.
