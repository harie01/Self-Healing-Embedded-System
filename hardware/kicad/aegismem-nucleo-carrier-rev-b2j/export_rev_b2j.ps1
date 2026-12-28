$ErrorActionPreference = 'Stop'
$cli = 'C:\Program Files\KiCad\10.0\bin\kicad-cli.exe'
$root = 'D:\Development\AegisMem-KiCad\Self-Healing-Embedded-System\hardware\kicad\aegismem-nucleo-carrier-rev-b2j'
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
Run-KiCad @('pcb','export','ipcd356','--output',(Join-Path $rel 'board-test-netlist.d356'),$pcb)
Run-KiCad @('pcb','export','step','--output',(Join-Path $rel 'assembly.step'),'--force','--subst-models',$pcb)
Run-KiCad @('pcb','export','pdf','--output',(Join-Path $rel 'board-layers.pdf'),'--layers','F.Cu,B.Cu,F.SilkS,F.Mask,B.Mask,Edge.Cuts','--mode-multipage','--check-zones',$pcb)

$sumFile = Join-Path $rel 'SHA256SUMS.csv'
$files = Get-ChildItem $rel -File -Recurse | Where-Object { $_.FullName -ne $sumFile } | Sort-Object FullName
$hashes = foreach ($f in $files) {
  $h = Get-FileHash -Algorithm SHA256 -LiteralPath $f.FullName
  [PSCustomObject]@{ Path = $f.FullName.Substring($rel.Length + 1); Bytes = $f.Length; SHA256 = $h.Hash }
}
$hashes | Export-Csv -NoTypeInformation -Encoding UTF8 $sumFile
Write-Output ("Exported {0} files under {1}" -f $files.Count,$rel)
Get-ChildItem $rel -File -Recurse | Select-Object FullName,Length
