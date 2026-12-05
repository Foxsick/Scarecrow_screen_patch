param([uint32]$SlotRva=0x40F73E8)
$ErrorActionPreference='Stop'
Add-Type @'
using System;
using System.Collections.Generic;
public static class SlotRefs {
 public static uint[] Find(byte[] b,uint raw,uint rva,uint size,uint target) {
  var found=new List<uint>();
  for(int p=(int)raw;p+6<(long)raw+size;++p)
   if(b[p]==0x8b && (b[p+1]&0xc7)==5 &&
      (long)rva+p-raw+6+BitConverter.ToInt32(b,p+2)==target)
    found.Add(rva+(uint)p-raw);
  return found.ToArray();
 }
}
'@
$project=Split-Path $PSScriptRoot
$report=Get-Content (Join-Path $project 'analysis\game-report.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$b=[IO.File]::ReadAllBytes((Join-Path $project '..\ScarecrowRun.exe'))
$text=$report.PE.Sections | Where-Object Name -eq '.text'
$functions=$report.PE.NativeFunctions | Sort-Object RVA
$rows=foreach($address in [SlotRefs]::Find($b,$text.RawOffset,$text.RVA,$text.RawSize,$SlotRva)) {
    $function=$functions | Where-Object {$_.RVA -le $address} | Select-Object -Last 1
    [pscustomobject]@{Reference=('0x{0:X}' -f $address);Function=$function.Name;FunctionRVA=('0x{0:X}' -f $function.RVA)}
}
$rows | Format-Table -AutoSize
