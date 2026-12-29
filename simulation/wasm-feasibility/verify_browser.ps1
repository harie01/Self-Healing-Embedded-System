# Runs the actual WASM module in Microsoft Edge headless and compares it with native output.
# Run build_and_verify.ps1 first.
$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
$PythonCommand = Get-Command python.exe -ErrorAction SilentlyContinue
if (-not $PythonCommand) { throw "python.exe is required to serve the smoke-test files over localhost." }
if (-not (Test-Path -LiteralPath $Edge -PathType Leaf)) { throw "Microsoft Edge not found: $Edge" }
foreach ($file in @("browser_smoke.html", "native_output.txt", "build\aegismem.wasm")) {
    if (-not (Test-Path -LiteralPath (Join-Path $Here $file) -PathType Leaf)) {
        throw "Missing prerequisite: $file. Run build_and_verify.ps1 first."
    }
}

$port = 18765
$server = $null
$profile = Join-Path $env:TEMP ("aegismem-edge-smoke-" + [guid]::NewGuid().ToString("N"))
$stdout = Join-Path $env:TEMP ("aegismem-edge-out-" + [guid]::NewGuid().ToString("N") + ".txt")
$stderr = Join-Path $env:TEMP ("aegismem-edge-err-" + [guid]::NewGuid().ToString("N") + ".txt")
try {
    $server = Start-Process -FilePath $PythonCommand.Source -ArgumentList @("-m", "http.server", "$port", "--bind", "127.0.0.1", "--directory", $Here) -PassThru -WindowStyle Hidden
    Start-Sleep -Seconds 2
    if ($server.HasExited) { throw "Local HTTP server exited before the browser test." }
    $url = "http://127.0.0.1:$port/browser_smoke.html"
    $args = @("--headless", "--virtual-time-budget=5000", "--disable-gpu", "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--disable-background-networking", "--user-data-dir=$profile", "--dump-dom", $url)
    $browser = Start-Process -FilePath $Edge -ArgumentList $args -PassThru -Wait -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $joined = ""
    if (Test-Path -LiteralPath $stdout) { $joined = Get-Content -Raw -LiteralPath $stdout }
    $errText = ""
    if (Test-Path -LiteralPath $stderr) { $errText = Get-Content -Raw -LiteralPath $stderr }
    if ($browser.ExitCode -ne 0) { throw "Edge exited with code $($browser.ExitCode). STDERR: $errText" }
    if ($joined -notmatch 'data-status="PASS"') {
        Write-Output $joined
        Write-Output $errText
        throw "Browser WASM smoke test did not report PASS."
    }
    Write-Output "PASS: Microsoft Edge executed the actual WASM module and matched the native C reference."
    Write-Output "Browser exit code: $($browser.ExitCode)"
    Write-Output "URL tested: $url"
}
finally {
    if ($server -and -not $server.HasExited) { Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue }
    Remove-Item -LiteralPath $stdout, $stderr -Force -ErrorAction SilentlyContinue
}
