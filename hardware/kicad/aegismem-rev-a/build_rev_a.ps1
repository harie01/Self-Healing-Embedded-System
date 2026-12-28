# Rebuild AegisMem Rev A: schematic -> netlist -> pin-map check -> PCB -> route -> ERC/DRC.
# Run: powershell -ExecutionPolicy Bypass -File build_rev_a.ps1
# Override KiCad bin directory with: $env:KICAD_BIN = "C:\Program Files\KiCad\10.0\bin"
param(
    [switch]$SkipRoute
)
$ErrorActionPreference = "Stop"
$KICAD = if ($env:KICAD_BIN) { $env:KICAD_BIN } else { "C:\Program Files\KiCad\10.0\bin" }
if (-not (Test-Path $KICAD)) {
    throw "KiCad bin directory not found: $KICAD. Set `$env:KICAD_BIN to your KiCad bin path."
}
$PY = Join-Path $KICAD "python.exe"
$CLI = Join-Path $KICAD "kicad-cli.exe"
$P = Split-Path -Parent $MyInvocation.MyCommand.Path
$REPO = Resolve-Path (Join-Path $P "..\..\..")
$PIN_CHECK = Join-Path $REPO "hardware\tools\check_pin_map.py"
$REP = Join-Path $P "audit-current"
New-Item -ItemType Directory -Force $REP | Out-Null
Set-Location $P

Write-Host "[1/8] Generate schematic and BOM"
& python generate_schematic.py
if ($LASTEXITCODE -ne 0) { throw "Schematic generation failed" }

Write-Host "[2/8] Export XML netlist"
& $CLI sch export netlist --format kicadxml --output (Join-Path $P "aegismem-rev-a.xml") (Join-Path $P "aegismem-rev-a.kicad_sch")
if ($LASTEXITCODE -ne 0) { throw "Netlist export failed" }

Write-Host "[3/8] Run pin-map consistency checker (H-03)"
if (Test-Path $PIN_CHECK) {
    & python $PIN_CHECK --pin-map (Join-Path $P "pin-map.csv") --netlist (Join-Path $P "aegismem-rev-a.xml")
    if ($LASTEXITCODE -ne 0) { throw "Pin-map consistency check failed" }
} else {
    Write-Warning "Pin-map checker not found at $PIN_CHECK"
}

Write-Host "[4/8] Generate four-layer PCB"
& $PY generate_pcb.py
if ($LASTEXITCODE -ne 0) { throw "PCB generation failed" }

Write-Host "[5/8] Route outer signal layers and fill inner planes"
if ($SkipRoute) {
    Write-Host "  (skipped via -SkipRoute)"
} else {
    & $PY route_pcb.py
    if ($LASTEXITCODE -ne 0) { throw "Autorouting or plane fill failed" }
}

Write-Host "[6/8] Run ERC"
& $CLI sch erc --output (Join-Path $REP "erc-rev-a.rpt") --severity-all (Join-Path $P "aegismem-rev-a.kicad_sch")
if ($LASTEXITCODE -ne 0) { throw "ERC command failed" }

Write-Host "[7/8] Run DRC"
& $CLI pcb drc --output (Join-Path $REP "drc-rev-a.rpt") --severity-all --units mm --all-track-errors (Join-Path $P "aegismem-rev-a.kicad_pcb")
if ($LASTEXITCODE -ne 0) { throw "DRC command failed" }

Write-Host "[8/8] Verify reports"
$erc = Get-Content (Join-Path $REP "erc-rev-a.rpt") -Raw
$drc = Get-Content (Join-Path $REP "drc-rev-a.rpt") -Raw
if ($erc -notmatch "ERC messages:\s*0\s+Errors\s+0\s+Warnings") {
    throw "ERC is not clean. Inspect audit-current\erc-rev-a.rpt"
}
if ($drc -notmatch "Found 0 DRC violations" -or $drc -notmatch "Found 0 unconnected (items|pads)") {
    throw "DRC or connectivity is not clean. Inspect audit-current\drc-rev-a.rpt"
}

& $CLI sch export pdf --output (Join-Path $P "aegismem-rev-a-schematic.pdf") (Join-Path $P "aegismem-rev-a.kicad_sch")
if ($LASTEXITCODE -ne 0) { throw "Schematic PDF export failed" }

Write-Host ""
Write-Host "PASS: ERC 0 errors / 0 warnings; DRC 0 violations / 0 unconnected items."
Write-Host "Reports: $REP"
Write-Host "Gerbers are intentionally withheld until datasheet, footprint and manufacturer checks are signed off."
