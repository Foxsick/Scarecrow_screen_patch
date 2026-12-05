param([Parameter(Mandatory=$true)][string]$Name,
      [string]$LlvmBin='C:\Program Files\Unity\Hub\Editor\6000.6.6f1\Editor\Data\PlaybackEngines\WebGLSupport\BuildTools\Emscripten\llvm')
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot
$report=Get-Content (Join-Path $project 'analysis\game-report.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$b=[IO.File]::ReadAllBytes((Join-Path $project '..\ScarecrowRun.exe'))
function Raw([long]$a) {
    $rva=$a-0x140000000
    foreach($s in $report.PE.Sections) {
        if($rva -ge $s.RVA -and $rva -lt $s.RVA+$s.RawSize){ return [int]($s.RawOffset+$rva-$s.RVA) }
    }
    return -1
}
$function=$report.PE.NativeFunctions | Where-Object Name -eq $Name | Select-Object -First 1
if(!$function){throw "Function not indexed: $Name"}
$pdata=$report.PE.Sections | Where-Object Name -eq '.pdata'
$end=0
for($p=[int]$pdata.RawOffset;$p -lt $pdata.RawOffset+$pdata.RawSize;$p+=12) {
    if([BitConverter]::ToUInt32($b,$p) -eq $function.RVA){$end=[BitConverter]::ToUInt32($b,$p+4);break}
}
if(!$end){throw 'No unwind extent found'}
$names=@{}
foreach($f in $report.PE.NativeFunctions){$names[[long]$f.RVA+0x140000000]=$f.Name}
$startAddress='--start-address=0x{0:X}' -f ([long]$function.RVA+0x140000000)
$stopAddress='--stop-address=0x{0:X}' -f ([long]$end+0x140000000)
$lines=& (Join-Path $LlvmBin 'llvm-objdump.exe') -d $startAddress $stopAddress (Join-Path $project '..\ScarecrowRun.exe')
if($LASTEXITCODE){throw 'Disassembler failed'}
$annotated=foreach($line in $lines) {
    $extra=''
    $m=[regex]::Match($line,'callq\s+0x([0-9a-f]+)')
    if($m.Success){$a=[Convert]::ToInt64($m.Groups[1].Value,16);if($names.ContainsKey($a)){$extra=' ; CALL '+$names[$a]}}
    $m=[regex]::Match($line,'movl.*# 0x([0-9a-f]+)')
    if($m.Success){
        $a=[Convert]::ToInt64($m.Groups[1].Value,16);$p=Raw ($a-8)
        if($p -ge 0){
            $sp=Raw ([BitConverter]::ToUInt64($b,$p))
            if($sp -ge 0){
                $n=0;while($n -lt 100 -and $b[$sp+$n] -ge 32 -and $b[$sp+$n] -le 126){$n++}
                if($n){$extra+=' ; VAR '+[Text.Encoding]::ASCII.GetString($b,$sp,$n)}
            }
        }
    }
    $m=[regex]::Match($line,'(?:movsd|mulsd|divsd|addsd|subsd).*# 0x([0-9a-f]+)')
    if($m.Success){$p=Raw ([Convert]::ToInt64($m.Groups[1].Value,16));if($p -ge 0){$extra+=' ; DOUBLE '+[BitConverter]::ToDouble($b,$p)}}
    $line+$extra
}
$safe=$Name -replace '[^A-Za-z0-9_-]','_'
$file=Join-Path $project "analysis\$safe.asm"
$annotated | Set-Content -LiteralPath $file -Encoding UTF8
Write-Output $file
$annotated | Select-String -Pattern '; (VAR|CALL|DOUBLE)'
