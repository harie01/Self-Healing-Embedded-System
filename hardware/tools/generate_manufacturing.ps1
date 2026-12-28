# M-02: Automated Manufacturing Package Generator with Strict Release Gates
# Exports Gerbers, Excellon drill files, pick-and-place POS CSV, and BOM CSV for AegisMem Rev A.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File hardware\tools\generate_manufacturing.ps1 -AllowPrototypeExport
#
# Strict release gate: refuses to export unless:
#   1. Pin-map checker (H-03) passes with 0 errors
#   2. KiCad ERC reports 0 errors / 0 warnings
#   3. KiCad DRC reports 0 violations / 0 unconnected items
#   4. Either -AllowPrototypeExport is passed (for prototype review) OR all open Rev A fab gates are signed off.

param(
    [switch]$AllowPrototypeExport
)

$ErrorActionPreference = "Stop"
$REPO = Resolve-Path (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "..\..")
$HW = Join-Path $REPO "hardware\kicad\aegismem-rev-a"
$OUT = Join-Path $HW "mfg"
$GERBERS = Join-Path $OUT "gerbers"
$REP = Join-Path $OUT "reports"

$KICAD = if ($env:KICAD_BIN) { $env:KICAD_BIN } else { "C:\Program Files\KiCad\10.0\bin" }
$CLI = Join-Path $KICAD "kicad-cli.exe"
if (-not (Test-Path $CLI)) {
    throw "kicad-cli.exe not found at $CLI. Set `$env:KICAD_BIN to your KiCad bin path."
}

if (-not $AllowPrototypeExport) {
    Write-Error "BLOCKED BY RELEASE GATE: Rev A still has open fabrication gates (MPN suffixes, fab capability, physical verification). Pass -AllowPrototypeExport to generate a NON-FABRICATION review bundle."
    exit 1
}

New-Item -ItemType Directory -Force $GERBERS | Out-Null
New-Item -ItemType Directory -Force $REP | Out-Null

$SCH = Join-Path $HW "aegismem-rev-a.kicad_sch"
$PCB = Join-Path $HW "aegismem-rev-a.kicad_pcb"
$XML = Join-Path $HW "aegismem-rev-a.xml"

Write-Host "[Gate 1/3] Pin-map consistency check (H-03)"
& python (Join-Path $REPO "hardware\tools\check_pin_map.py") --pin-map (Join-Path $HW "pin-map.csv") --netlist $XML
if ($LASTEXITCODE -ne 0) { throw "RELEASE GATE FAILED: pin-map check failed" }

Write-Host "[Gate 2/3] KiCad ERC"
$ERC_RPT = Join-Path $REP "erc-mfg-gate.rpt"
& $CLI sch erc --output $ERC_RPT --severity-all $SCH
if ($LASTEXITCODE -ne 0) { throw "ERC command failed" }
$erc = Get-Content $ERC_RPT -Raw
if ($erc -notmatch "ERC messages:\s*0\s+Errors\s+0\s+Warnings") {
    throw "RELEASE GATE FAILED: ERC is not clean. See $ERC_RPT"
}

Write-Host "[Gate 3/3] KiCad DRC"
$DRC_RPT = Join-Path $REP "drc-mfg-gate.rpt"
& $CLI pcb drc --output $DRC_RPT --severity-all --units mm --all-track-errors $PCB
if ($LASTEXITCODE -ne 0) { throw "DRC command failed" }
$drc = Get-Content $DRC_RPT -Raw
if ($drc -notmatch "Found 0 DRC violations" -or $drc -notmatch "Found 0 unconnected (items|pads)") {
    throw "RELEASE GATE FAILED: DRC or connectivity is not clean. See $DRC_RPT"
}

Write-Host "[Export 1/4] Gerbers (4-layer + mask + silk + Edge.Cuts)"
& $CLI pcb export gerbers --output $GERBERS --layers "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts" $PCB
if ($LASTEXITCODE -ne 0) { throw "Gerber export failed" }

Write-Host "[Export 2/4] Excellon drill files"
& $CLI pcb export drill --output $GERBERS --format excellon --excellon-units mm $PCB
if ($LASTEXITCODE -ne 0) { throw "Drill export failed" }

Write-Host "[Export 3/4] Pick-and-place position CSV"
& $CLI pcb export pos --output (Join-Path $OUT "aegismem-rev-a-pos.csv") --format csv --units mm --side both $PCB
if ($LASTEXITCODE -ne 0) { throw "Pick-and-place export failed" }

Write-Host "[Export 4/4] Copy verified BOM CSV"
Copy-Item -Force (Join-Path $HW "bom.csv") (Join-Path $OUT "aegismem-rev-a-bom.csv")

"PROTOTYPE REVIEW EXPORT ONLY - NOT APPROVED FOR FABRICATION" | Set-Content (Join-Path $OUT "DO_NOT_FABRICATE_WITHOUT_SIGNOFF.txt")

Write-Host ""
Write-Host "PASS: Prototype manufacturing bundle generated at $OUT"
Write-Host "NOTE: DO_NOT_FABRICATE_WITHOUT_SIGNOFF.txt written because Rev A release gates remain open."
