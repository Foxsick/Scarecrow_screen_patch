param([string]$LlvmBin)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (!$LlvmBin) {
    $clang = Get-Command clang.exe -ErrorAction SilentlyContinue
    if ($clang) { $LlvmBin = Split-Path $clang.Source }
    else {
        $editors = 'C:\Program Files\Unity\Hub\Editor'
        if (Test-Path $editors) {
            $candidate = Get-ChildItem -LiteralPath $editors -Directory |
                ForEach-Object { Join-Path $_.FullName 'Editor\Data\PlaybackEngines\WebGLSupport\BuildTools\Emscripten\llvm' } |
                Where-Object { Test-Path (Join-Path $_ 'clang.exe') } | Select-Object -First 1
            if ($candidate) { $LlvmBin = $candidate }
        }
    }
}
if (!$LlvmBin) { throw 'Clang/LLD not found. Pass -LlvmBin with the LLVM bin directory.' }
$clangPath = Join-Path $LlvmBin 'clang.exe'
$linkPath = Join-Path $LlvmBin 'lld.exe'
foreach ($tool in @($clangPath, $linkPath)) { if (!(Test-Path $tool)) { throw "Missing tool: $tool" } }
$build = Join-Path $PSScriptRoot 'build'
$dist = Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Force -Path $build, $dist | Out-Null
& $linkPath -flavor link /lib /machine:x64 "/def:$PSScriptRoot\src\kernel32.def" "/out:$build\kernel32.lib"
if ($LASTEXITCODE) { throw 'Import library generation failed.' }
& $clangPath --target=x86_64-pc-windows-msvc -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -fno-stack-protector -ffreestanding -c "$PSScriptRoot\src\diagnostic.cpp" -o "$build\diagnostic.obj"
if ($LASTEXITCODE) { throw 'C++ compilation failed.' }
& $clangPath --target=x86_64-pc-windows-msvc -std=c++17 -O2 -Wall -Wextra -Werror -DSCP_NO_CRT=1 -fno-exceptions -fno-rtti -fno-stack-protector -ffreestanding -c "$PSScriptRoot\src\camera_diagnostics.cpp" -o "$build\camera_diagnostics.obj"
if ($LASTEXITCODE) { throw 'Camera diagnostics compilation failed.' }
& $clangPath --target=x86_64-pc-windows-msvc -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -fno-stack-protector -ffreestanding -c "$PSScriptRoot\src\ultrawide.cpp" -o "$build\ultrawide.obj"
if ($LASTEXITCODE) { throw 'Ultrawide prototype compilation failed.' }
& $clangPath --target=x86_64-pc-windows-msvc -c "$PSScriptRoot\src\version_thunks.S" -o "$build\version_thunks.obj"
if ($LASTEXITCODE) { throw 'ASM compilation failed.' }
& $linkPath -flavor link /dll /machine:x64 /entry:DllMain /nodefaultlib /dynamicbase /nxcompat /opt:ref /opt:icf "/def:$PSScriptRoot\src\version.def" "/out:$dist\version.dll" "$build\diagnostic.obj" "$build\camera_diagnostics.obj" "$build\ultrawide.obj" "$build\version_thunks.obj" "$build\kernel32.lib"
if ($LASTEXITCODE) { throw 'DLL link failed.' }
Copy-Item -LiteralPath "$PSScriptRoot\ScarecrowScreenPatch.ini" -Destination $dist -Force
Write-Host "Built: $dist\version.dll (ultrawide prototype)"
