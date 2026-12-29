# M2 archive provenance correction ? 2026-12-29

## Current tracked artifacts

| Campaign | Rows | Columns | Current tracked SHA-256 | Historical documented SHA-256 |
|---|---:|---:|---|---|
| results/m2/raw_trials.csv | 1800 | 29 | cedf33289e70c6074c3cb9bc06e880973608bef179a7cc38119a6dc669ac1906 | B188D352?802C |
| results/m2/campaign_900/raw_trials.csv | 900 | 29 | 7f08aa6c2dae4c311fb50eb1559b3620b0d50f5d2d8e66b01bca06fb8d7d09bc | 1D9D9165?A127 |

The 1,800-trial copies in results/m2_current_library/ and results/m2_postfix_engine/ were found
byte-identical to the currently tracked results/m2/raw_trials.csv; they do not contain the
historical B188D352 byte stream.

## What Git history proves

bb514df is the only commit in the available history that touches results/m2/raw_trials.csv. It adds
the current tracked file with the CEDF3328? hash. There is no earlier B188D352 blob for this path
in Git history. Therefore the historical B188D352 output cannot be recovered by checking out an
earlier Git version of this file.

## What the supplied investigation log reports

The investigation log supplied with this task reports that all 1,800 regenerated rows from the
archived binary compared equal to the current tracked CSV, while the regenerated file hash was
B188D352. That is evidence of row-level equality with byte-level inequality, not proof of the exact
byte-level cause. The two byte streams are not both available in this checkout, so encoding,
quoting, line endings, and other serialization differences have not been isolated here.

The 900-trial row-level comparison was not established by that investigation log and remains
unverified.

## Archived binary availability

The verifier expects the archived library SHA-256 recorded in results/m2/summary.json:

095d82b8dff07a765e51c0e8a1b2e83ca01c8bec1c9e4b51a93e694a32cf5cc6

Expected path: results/m2/archive/libaegismem_archived_095d82b8.dll.

Present in this checkout: False.

The available GitHub Actions artifacts were engineering-report ZIPs; none supplied the archived
DLL. The verifier now reports the missing binary as UNAVAILABLE and exits with code 2 rather than
throwing a file-not-found exception or pretending reproduction succeeded.

## Verifier correction

experiments/verify_m2_reproduction.py now compares CSV column order and every parsed row value,
reports byte-hash differences separately when parsed records are identical, still fails on schema
or row-value differences, still requires the exact archived library hash, and reports a missing
archive binary as unavailable.

No raw campaign CSV was overwritten or regenerated into the tracked archive. Restore the original
DLL and historical byte streams before making a byte-for-byte reproduction claim. The verifier's
semantic comparison will then establish the 900-trial row result as well.
