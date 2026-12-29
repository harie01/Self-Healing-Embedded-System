$ErrorActionPreference = 'Stop'
$root = (Resolve-Path $PSScriptRoot).Path
$cli = $null
if ($env:KICAD_BIN) {
  $candidate = Join-Path $env:KICAD_BIN 'kicad-cli.exe'
  if (Test-Path -LiteralPath $candidate -PathType Leaf) { $cli = $candidate }
}
if (-not $cli) {
  $command = Get-Command 'kicad-cli.exe' -ErrorAction SilentlyContinue
  if ($command) { $cli = $command.Source }
}
if (-not $cli) {
  $candidate = 'C:\Program Files\KiCad\10.0\bin\kicad-cli.exe'
  if (Test-Path -LiteralPath $candidate -PathType Leaf) { $cli = $candidate }
}
if (-not $cli) { throw 'KiCad CLI not found. Add it to PATH or set KICAD_BIN to its bin directory.' }
$rel = Join-Path $root 'release'
$pcb = Join-Path $root 'aegismem-nucleo-carrier.kicad_pcb'
$sch = Join-Path $root 'aegismem-nucleo-carrier.kicad_sch'
New-Item -ItemType Directory -Force -Path $rel,(Join-Path $rel 'gerbers'),(Join-Path $rel 'drill') | Out-Null

function Run-KiCad([string[]]$CliArgs) {
  & $cli @CliArgs
  if ($LASTEXITCODE -ne 0) { throw "KiCad command failed ($LASTEXITCODE): $($CliArgs -join ' ')" }
}

Run-KiCad @('pcb','drc','--schematic-parity','--refill-zones','--severity-all','--exit-code-violations','--output',(Join-Path $rel 'final-drc.rpt'),$pcb)
Run-KiCad @('sch','erc','--severity-all','--exit-code-violations','--output',(Join-Path $rel 'final-erc.rpt'),$sch)
Run-KiCad @('pcb','export','gerbers','--output',(Join-Path $rel 'gerbers'),'--layers','F.Cu,B.Cu,F.Mask,B.Mask,F.SilkS,B.SilkS,Edge.Cuts,F.Fab,B.Fab','--check-zones','--board-plot-params',$pcb)
Run-KiCad @('pcb','export','drill','--output',(Join-Path $rel 'drill'),'--format','excellon','--drill-origin','absolute','--excellon-units','mm','--excellon-separate-th','--generate-map','--map-format','pdf','--generate-report','--report-path',(Join-Path $rel 'drill\drill-report.rpt'),$pcb)
Run-KiCad @('pcb','export','pos','--output',(Join-Path $rel 'placement-all.csv'),'--side','both','--format','csv','--units','mm',$pcb)
Run-KiCad @('pcb','export','pos','--output',(Join-Path $rel 'placement-smd.csv'),'--side','both','--format','csv','--units','mm','--smd-only',$pcb)
Run-KiCad @('sch','export','pdf','--output',(Join-Path $rel 'schematic.pdf'),$sch)
Run-KiCad @('sch','export','bom','--output',(Join-Path $rel 'schematic-bom.csv'),$sch)
Run-KiCad @('sch','export','netlist','--output',(Join-Path $rel 'schematic.net'),$sch)
$netlistPath = Join-Path $rel 'schematic.net'
$netlistText = [System.IO.File]::ReadAllText($netlistPath)
$netlistText = [regex]::Replace($netlistText, '(?m)^(\s*\(source\s+)"[^"]*"(\s*\))$', '$1"aegismem-nucleo-carrier.kicad_sch"$2')
[System.IO.File]::WriteAllText($netlistPath, $netlistText, [System.Text.UTF8Encoding]::new($false))
if ($netlistText -match '(?m)^\s*\(source\s+"[A-Za-z]:\\') { throw 'Schematic netlist still contains an absolute workstation path.' }
Run-KiCad @('pcb','export','ipcd356','--output',(Join-Path $rel 'board-test-netlist.d356'),$pcb)
Run-KiCad @('pcb','export','step','--output',(Join-Path $rel 'assembly.step'),'--force','--subst-models',$pcb)
Run-KiCad @('pcb','export','pdf','--output',(Join-Path $rel 'board-layers.pdf'),'--layers','F.Cu,B.Cu,F.SilkS,F.Mask,B.Mask,Edge.Cuts','--mode-multipage','--check-zones',$pcb)

# Regenerate review visuals from the same authoritative native sources as the manufacturing exports.
$renders = Join-Path $root 'renders'
New-Item -ItemType Directory -Force -Path $renders,(Join-Path $renders 'layers'),(Join-Path $renders 'schematic') | Out-Null
Run-KiCad @('pcb','render','--output',(Join-Path $renders 'aegismem-b2j-top.png'),'--width','2000','--height','1500','--side','top','--quality','high','--floor','--zoom','1.1',$pcb)
Run-KiCad @('pcb','render','--output',(Join-Path $renders 'aegismem-b2j-bottom.png'),'--width','2000','--height','1500','--side','bottom','--quality','high','--floor','--zoom','1.1',$pcb)
Run-KiCad @('pcb','export','svg','--output',(Join-Path $renders 'layers'),'--layers','F.Cu,F.SilkS,F.Mask,Edge.Cuts','--mode-multi','--page-size-mode','2','--fit-page-to-board','--check-zones',$pcb)
Run-KiCad @('pcb','export','svg','--output',(Join-Path $renders 'layers'),'--layers','B.Cu,B.SilkS,B.Mask,Edge.Cuts','--mirror','--mode-multi','--page-size-mode','2','--fit-page-to-board','--check-zones',$pcb)
Run-KiCad @('sch','export','svg','--output',(Join-Path $renders 'schematic'),$sch)

# Normalize text manufacturing exports to LF before hashing so the manifest is stable across OS checkouts.
$textExtensions = @('.csv','.rpt','.txt','.md','.drl','.gbr','.gbrjob','.d356','.net')
Get-ChildItem $rel -File -Recurse | Where-Object { $textExtensions -contains $_.Extension.ToLowerInvariant() } | ForEach-Object {
  $content = [System.IO.File]::ReadAllText($_.FullName)
  $content = [regex]::Replace($content, "`r`n?", "`n")
  [System.IO.File]::WriteAllText($_.FullName, $content, [System.Text.UTF8Encoding]::new($false))
}

# KiCad's SVG exporter leaves whitespace at line ends; trim it for clean, reviewable diffs.
Get-ChildItem $renders -File -Recurse -Filter '*.svg' | ForEach-Object {
  $content = [System.IO.File]::ReadAllText($_.FullName)
  $content = [regex]::Replace($content, "`r`n?", "`n")
  $lines = $content -split "`n" | ForEach-Object { $_.TrimEnd() }
  $content = ($lines -join "`n").TrimEnd() + "`n"
  [System.IO.File]::WriteAllText($_.FullName, $content, [System.Text.UTF8Encoding]::new($false))
}

$sumFile = Join-Path $rel 'SHA256SUMS.csv'
$files = Get-ChildItem $rel -File -Recurse | Where-Object { $_.FullName -ne $sumFile } | Sort-Object FullName
$hashes = foreach ($f in $files) {
  $h = Get-FileHash -Algorithm SHA256 -LiteralPath $f.FullName
  [PSCustomObject]@{ Path = $f.FullName.Substring($rel.Length + 1).Replace('\','/'); Bytes = $f.Length; SHA256 = $h.Hash }
}
$hashes | Export-Csv -NoTypeInformation -Encoding UTF8 $sumFile
$manifestText = [System.IO.File]::ReadAllText($sumFile)
$manifestText = [regex]::Replace($manifestText, "`r`n?", "`n")
[System.IO.File]::WriteAllText($sumFile, $manifestText, [System.Text.UTF8Encoding]::new($false))
Write-Output ("Exported {0} files under {1}" -f $files.Count,$rel)
Get-ChildItem $rel -File -Recurse | Select-Object FullName,Length
