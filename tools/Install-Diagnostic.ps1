param(
    [string]$GameDirectory = (Join-Path $PSScriptRoot '..\..'),
    [string]$BuildDirectory = (Join-Path $PSScriptRoot '..\dist')
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$game = (Resolve-Path -LiteralPath $GameDirectory).Path
$exe = Join-Path $game 'ScarecrowRun.exe'
$expected = '37D2797722FA093021313DD9344D4F64B22289F9CCEBA3643727F031022E0D44'
if (!(Test-Path -LiteralPath $exe) -or (Get-FileHash -LiteralPath $exe).Hash -ne $expected) {
    throw 'This diagnostic was inspected for a different ScarecrowRun.exe. Re-analyze before installing.'
}
if (Get-Process -Name ScarecrowRun -ErrorAction SilentlyContinue) { throw 'Close the game before installing.' }
$files = @('version.dll', 'ScarecrowScreenPatch.ini')
$pending = @()
foreach ($name in $files) {
    $source = Join-Path $BuildDirectory $name
    if (!(Test-Path -LiteralPath $source)) { throw "Build first: missing $name" }
    if (Test-Path -LiteralPath (Join-Path $game $name)) {
        if ($name -eq 'ScarecrowScreenPatch.ini') { continue } # Preserve user settings on reinstall.
        throw "Refusing to overwrite existing $name"
    }
    $pending += $name
}
$copied = @()
try {
    foreach ($name in $pending) {
        $target = Join-Path $game $name
        [IO.File]::Copy((Join-Path $BuildDirectory $name), $target, $false)
        $copied += $target
    }
} catch {
    foreach ($target in $copied) { Remove-Item -LiteralPath $target }
    throw
}
Write-Host 'Prototype installed. Launch the game normally; inspect ScarecrowScreenPatch.log beside the EXE.'
Write-Host 'Ultrawide camera changes are controlled by [Display] Enabled (default 1).'
