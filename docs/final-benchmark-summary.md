# AegisMem — Final Benchmark Summary (M2 & M3)

**Evidence class:** Compiled host C-engine simulation — **not** physical hardware measurements or field reliability claims.

## 1. M3 Sequential Permanent-Fault Campaign Audit (`results/m3_after_fail_closed/`)

Direct verification of `results/m3_after_fail_closed/raw_trials.csv`:
- **Total trials:** `4,800` (`k = 1..16` × 3 architectures × `100` trials/k)
- **Unique `(k, architecture)` groups:** `48`
- **Paired seed consistency (`seed = 20270101 + k*100000 + trial_index`):** **Verified (`True` across all 16 fault counts and 3 architectures)**
- **Summary vs raw CSV mismatches:** **`0`**
- **Total `silent_corruption` across all 4,800 trials:** **`0`**
- **Total `aegismem` `flagged_golden_fallback` across all 1,600 AegisMem trials:** **`0`**

| Faults `k` | `watchdog_only` Survival | `dual_bank` Survival | `aegismem` Survival | `aegismem` Explicit Fail-Closed | `aegismem` Golden Fallback | Silent Corruption |
| :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| 1 | 0.00% | 100.00% | **100.00%** | 0.00% | 0.00% | 0 |
| 2–9 | 0.00% | 0.00% | **100.00%** | 0.00% | 0.00% | 0 |
| 10–16 | 0.00% | 0.00% | 0.00% | **100.00%** | **0.00%** (down from 90–100% pre-fix) | 0 |

### Reproducibility Command
```powershell
python experiments\run_m3_sequential.py --trials 100 --max-faults 16 --seed 20270101 --lib results\m3_after_fail_closed\libaegismem_fail_closed.dll --out results\m3_after_fail_closed
```

## 2. M2 Archived Evidence (`results/m2/`)
- Both archived campaigns (`campaign_900` and `extended_1800`) and the original shared library (`c_core/libaegismem.dll`, SHA-256 `095D82B8DFF07A765E51C0E8A1B2E83CA01C8BEC1C9E4B51A93E694A32CF5CC6`) remain **untouched**.
- Re-running `verify_m2_reproduction.py` matches archived raw CSVs; `summary.json` / `REPORT.md` differ only on `engine_source_sha256` because `c_core/src/aegismem_engine.c` now contains the fail-closed fix.
