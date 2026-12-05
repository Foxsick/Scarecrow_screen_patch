param(
    [string]$GameDirectory = (Join-Path $PSScriptRoot '..\..'),
    [string]$BuildDirectory = (Join-Path $PSScriptRoot '..\dist')
)
$ErrorActionPreference = 'Stop'
$game = (Resolve-Path -LiteralPath $GameDirectory).Path
if (Get-Process -Name ScarecrowRun -ErrorAction SilentlyContinue) { throw 'Close the game before uninstalling.' }
$installed = Join-Path $game 'version.dll'
$built = Join-Path $BuildDirectory 'version.dll'
if (Test-Path -LiteralPath $installed) {
    if (!(Test-Path -LiteralPath $built) -or (Get-FileHash -LiteralPath $installed).Hash -ne (Get-FileHash -LiteralPath $built).Hash) {
        throw 'Installed version.dll differs from this build; refusing to remove it.'
    }
    Remove-Item -LiteralPath $installed
}
Write-Host 'Screen patch DLL removed. INI and log retained.'
