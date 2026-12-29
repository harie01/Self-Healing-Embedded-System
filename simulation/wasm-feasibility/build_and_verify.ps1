# Reproducible native-versus-WASM parity test using the repository's actual C core.
# Requires MSYS2 UCRT64 clang/wasm-ld/gcc and Node.js.
# Run from any directory:
# powershell -ExecutionPolicy Bypass -File simulation\wasm-feasibility\build_and_verify.ps1
$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Root = Split-Path -Parent (Split-Path -Parent $Here)
$Core = Join-Path $Root "c_core"
$Out = Join-Path $Here "build"
$Clang = "C:\msys64\ucrt64\bin\clang.exe"
$Lld = "C:\msys64\ucrt64\bin\wasm-ld.exe"
$Gcc = "C:\msys64\ucrt64\bin\gcc.exe"
$Node = "C:\Program Files\nodejs\node.exe"
$Runner = Join-Path $Here "wasm_run.js"
$WasmPath = Join-Path $Out "aegismem.wasm"
$NativeExe = Join-Path $Out "native_run.exe"

foreach ($tool in @($Clang, $Lld, $Gcc, $Node)) {
    if (-not (Test-Path -LiteralPath $tool -PathType Leaf)) {
        throw "Required tool not found: $tool"
    }
}
if (-not (Test-Path -LiteralPath $Core -PathType Container)) {
    throw "C core directory not found: $Core"
}
if (-not (Test-Path -LiteralPath $Runner -PathType Leaf)) {
    throw "WASM runner not found: $Runner"
}

New-Item -ItemType Directory -Force $Out | Out-Null
$inc = @("-I$Here", "-I$Core\include")
$names = @("aegismem_ecc", "aegismem_sim_hal", "aegismem_journal", "aegismem_engine")
$srcs = @($names | ForEach-Object { Join-Path $Core "src\$_.c" })
foreach ($source in $srcs) {
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "Required C source not found: $source"
    }
}

Write-Output "== Compile WASM objects =="
$wobjs = @()
foreach ($source in $srcs) {
    $object = Join-Path $Out ("w_" + [IO.Path]::GetFileNameWithoutExtension($source) + ".o")
    & $Clang --target=wasm32 -std=c99 -O2 -ffreestanding -nostdlib -Wall -Wextra -Wno-unused-parameter @inc -c $source -o $object
    if ($LASTEXITCODE -ne 0) { throw "WASM compilation failed for $source (exit $LASTEXITCODE)" }
    $wobjs += $object
}
$shimObject = Join-Path $Out "w_shim.o"
& $Clang --target=wasm32 -std=c99 -O2 -ffreestanding -nostdlib "-I$Here" -c (Join-Path $Here "libc_shim.c") -o $shimObject
if ($LASTEXITCODE -ne 0) { throw "WASM libc shim compilation failed (exit $LASTEXITCODE)" }
$wobjs += $shimObject

$apiObject = Join-Path $Out "w_api.o"
& $Clang --target=wasm32 -std=c99 -O2 -ffreestanding -nostdlib @inc -c (Join-Path $Here "wasm_api.c") -o $apiObject
if ($LASTEXITCODE -ne 0) { throw "WASM API compilation failed (exit $LASTEXITCODE)" }
$wobjs += $apiObject

Write-Output "== Link WASM module =="
& $Lld --no-entry --export-memory --export=api_init --export=api_tick --export=api_inject_stuck --export=api_sys_state --export=api_task_mode --export=api_task_active --export=api_telemetry_alive -o $WasmPath $wobjs
if ($LASTEXITCODE -ne 0) { throw "WASM link failed (exit $LASTEXITCODE)" }
if (-not (Test-Path -LiteralPath $WasmPath -PathType Leaf)) { throw "WASM linker did not produce $WasmPath" }

Write-Output "== Compile native reference from identical C sources =="
$nobjs = @()
foreach ($source in $srcs) {
    $object = Join-Path $Out ("n_" + [IO.Path]::GetFileNameWithoutExtension($source) + ".o")
    & $Gcc -std=c99 -O2 @inc -c $source -o $object
    if ($LASTEXITCODE -ne 0) { throw "Native compilation failed for $source (exit $LASTEXITCODE)" }
    $nobjs += $object
}
$nativeApiObject = Join-Path $Out "n_api.o"
& $Gcc -std=c99 -O2 @inc -c (Join-Path $Here "wasm_api.c") -o $nativeApiObject
if ($LASTEXITCODE -ne 0) { throw "Native API compilation failed (exit $LASTEXITCODE)" }
$nobjs += $nativeApiObject
& $Gcc -std=c99 -O2 @inc -o $NativeExe (Join-Path $Here "driver.c") @nobjs
if ($LASTEXITCODE -ne 0) { throw "Native reference link failed (exit $LASTEXITCODE)" }

Write-Output "== Execute native reference =="
$native = @(& $NativeExe)
if ($LASTEXITCODE -ne 0) { throw "Native reference execution failed (exit $LASTEXITCODE)" }

Write-Output "== Execute WASM module in Node.js =="
$wasm = @(& $Node $Runner --wasm $WasmPath)
if ($LASTEXITCODE -ne 0) { throw "Node.js WASM execution failed (exit $LASTEXITCODE)" }

$nativeText = $native -join "`n"
$wasmText = $wasm -join "`n"
$nativePath = Join-Path $Here "native_output.txt"
$wasmOutputPath = Join-Path $Here "wasm_output.txt"
[IO.File]::WriteAllText($nativePath, $nativeText + "`n", [Text.Encoding]::ASCII)
[IO.File]::WriteAllText($wasmOutputPath, $wasmText + "`n", [Text.Encoding]::ASCII)

$same = [string]::Equals($nativeText, $wasmText, [StringComparison]::Ordinal)
Write-Output "native lines: $($native.Count)"
Write-Output "wasm lines:   $($wasm.Count)"
Write-Output "identical:    $same"
if (-not $same) {
    Write-Output "== Native/WASM difference =="
    Compare-Object -ReferenceObject $native -DifferenceObject $wasm
    throw "Native and WASM scenario outputs differ."
}
if ($native.Count -ne 11) { throw "Expected 11 output lines (init + 10 faults), got $($native.Count)" }
Write-Output "PASS: same C engine, same deterministic scenario, byte-for-byte equivalent text output."
