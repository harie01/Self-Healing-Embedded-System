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
$renders = Join-Path $root 'renders'
$repoRoot = (Resolve-Path (Join-Path $root '..\..\..')).Path
# Remove generated directories first so a new export cannot retain stale Gerbers,
# drill files, layer SVGs or source snapshots from an earlier board revision.
$generatedDirs = @(
  (Join-Path $rel 'gerbers'), (Join-Path $rel 'drill'), (Join-Path $rel 'source'),
  (Join-Path $rel 'renders'), (Join-Path $rel 'docs'),
  (Join-Path $renders 'layers'), (Join-Path $renders 'schematic')
)
foreach ($path in $generatedDirs) {
  if (Test-Path -LiteralPath $path) { Remove-Item -Recurse -Force -LiteralPath $path }
}
$generatedFiles = @(
  'final-drc.rpt','final-erc.rpt','placement-all.csv','placement-smd.csv',
  'schematic.pdf','schematic-bom.csv','schematic.net','board-test-netlist.d356',
  'assembly.step','board-layers.pdf','SHA256SUMS.csv','bom.csv','EXPORT-METADATA.json'
)
foreach ($name in $generatedFiles) {
  $path = Join-Path $rel $name
  if (Test-Path -LiteralPath $path) { Remove-Item -Force -LiteralPath $path }
}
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
# KiCad writes an absolute source path into the design block. Normalize it
# to a portable path before the release manifest is generated.
$portableSource = '(source "aegismem-nucleo-carrier.kicad_sch")'
$netlistText = [regex]::Replace(
  $netlistText,
  'source "[^"]*aegismem-nucleo-carrier.kicad_sch"',
  'source "aegismem-nucleo-carrier.kicad_sch"'
)
[System.IO.File]::WriteAllText($netlistPath, $netlistText, [System.Text.UTF8Encoding]::new($false))
if ($netlistText -match 'source "[A-Za-z]:') {
  throw 'Schematic netlist still contains an absolute workstation path.'
}
if (-not $netlistText.Contains($portableSource)) {
  throw 'Schematic netlist does not contain the portable relative source path.'
}
Run-KiCad @('pcb','export','ipcd356','--output',(Join-Path $rel 'board-test-netlist.d356'),$pcb)
Run-KiCad @('pcb','export','step','--output',(Join-Path $rel 'assembly.step'),'--force','--subst-models',$pcb)
Run-KiCad @('pcb','export','pdf','--output',(Join-Path $rel 'board-layers.pdf'),'--layers','F.Cu,B.Cu,F.SilkS,F.Mask,B.Mask,Edge.Cuts','--mode-multipage','--check-zones',$pcb)

# Regenerate review visuals from the same authoritative native sources as the manufacturing exports.
New-Item -ItemType Directory -Force -Path $renders,(Join-Path $renders 'layers'),(Join-Path $renders 'schematic') | Out-Null
if (-not (Test-Path -LiteralPath (Join-Path $renders 'aegismem-b2j-top.png') -PathType Leaf)) { $a }
if (-not (Test-Path -LiteralPath (Join-Path $renders 'aegismem-b2j-bottom.png') -PathType Leaf)) { $b }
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

# Bind this manufacturing package to the exact native source revision that was exported.
$sourceDir = Join-Path $rel 'source'
New-Item -ItemType Directory -Force -Path $sourceDir | Out-Null
$sourceFiles = @(
  @{ Source = $pcb; Name = 'aegismem-nucleo-carrier.kicad_pcb' },
  @{ Source = $sch; Name = 'aegismem-nucleo-carrier.kicad_sch' },
  @{ Source = (Join-Path $root 'aegismem-nucleo-carrier.kicad_pro'); Name = 'aegismem-nucleo-carrier.kicad_pro' },
  @{ Source = (Join-Path $root 'AegisMem.kicad_sym'); Name = 'AegisMem.kicad_sym' },
  @{ Source = (Join-Path $root 'sym-lib-table'); Name = 'sym-lib-table' },
  @{ Source = (Join-Path $root 'bom.csv'); Name = 'bom.csv' }
)
$sourceHashes = [ordered]@{}
foreach ($entry in $sourceFiles) {
  if (-not (Test-Path -LiteralPath $entry.Source -PathType Leaf)) { throw "Missing source input: $($entry.Source)" }
  $destination = Join-Path $sourceDir $entry.Name
  Copy-Item -Force -LiteralPath $entry.Source -Destination $destination
  $sourceHashes[$entry.Name] = (Get-FileHash -Algorithm SHA256 -LiteralPath $entry.Source).Hash.ToUpperInvariant()
}
Copy-Item -Force -LiteralPath (Join-Path $root 'bom.csv') -Destination (Join-Path $rel 'bom.csv')
$metadata = [ordered]@{
  schema_version = 1
  revision = 'B2-J'
  exported_utc = [DateTime]::UtcNow.ToString('o')
  kicad_cli_version = ((& $cli version 2>&1 | Out-String).Trim())
  source_sha256 = $sourceHashes
  export_script = 'export_rev_b2j.ps1'
}
$metadataJson = $metadata | ConvertTo-Json -Depth 8
[System.IO.File]::WriteAllText((Join-Path $rel 'EXPORT-METADATA.json'), $metadataJson + [Environment]::NewLine, [System.Text.UTF8Encoding]::new($false))

# Include the review renders and validation documents inside the release package too.
Copy-Item -Recurse -Force -LiteralPath $renders -Destination (Join-Path $rel 'renders')
$docsDir = Join-Path $rel 'docs'
New-Item -ItemType Directory -Force -Path $docsDir | Out-Null
foreach ($doc in @('docs/hardware/physical-validation-plan-rev-b2j.md','docs/hardware/datasheet-verification.md','docs/board-portability.md')) {
  $sourceDoc = Join-Path $repoRoot $doc
  if (Test-Path -LiteralPath $sourceDoc -PathType Leaf) {
    Copy-Item -Force -LiteralPath $sourceDoc -Destination $docsDir
  }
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
