param([string]$GameExe = (Join-Path $PSScriptRoot '..\..\ScarecrowRun.exe'))
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Text;
public static class ScarecrowPE {
    public sealed class Section {
        public string Name;
        public uint RVA, VirtualSize, RawOffset, RawSize, Flags;
    }
    public sealed class Reference {
        public string Kind;
        public uint RVA;
    }
    public sealed class Symbol {
        public string Name;
        public uint StringRVA;
        public List<Reference> References = new List<Reference>();
    }
    public sealed class Result {
        public string Machine;
        public ulong ImageBase;
        public uint TimeDateStamp;
        public List<Section> Sections = new List<Section>();
        public List<Symbol> Symbols = new List<Symbol>();
        public List<NativeFunction> NativeFunctions = new List<NativeFunction>();
    }
    public sealed class NativeFunction { public string Name; public uint RVA; }
    static int Raw(Result result, ulong rva) {
        foreach(var s in result.Sections)
            if(rva>=s.RVA && rva-s.RVA<s.RawSize) return (int)(s.RawOffset+rva-s.RVA);
        return -1;
    }
    public static Result Read(byte[] b) {
        if (b.Length < 64 || b[0] != 77 || b[1] != 90) throw new Exception("Not a PE file");
        int pe = BitConverter.ToInt32(b, 60);
        if (pe < 64 || pe + 256 > b.Length || BitConverter.ToUInt32(b, pe) != 0x4550)
            throw new Exception("Invalid PE header");
        if (BitConverter.ToUInt16(b, pe + 4) != 0x8664 || BitConverter.ToUInt16(b, pe + 24) != 0x20b)
            throw new Exception("Expected x64 PE32+");
        var result = new Result { Machine = "AMD64", ImageBase = BitConverter.ToUInt64(b, pe + 48),
            TimeDateStamp = BitConverter.ToUInt32(b, pe + 8) };
        int count = BitConverter.ToUInt16(b, pe + 6);
        int table = pe + 24 + BitConverter.ToUInt16(b, pe + 20);
        for (int i = 0; i < count; ++i) {
            int s = table + 40 * i;
            if (s + 40 > b.Length) throw new Exception("Truncated section table");
            var section = new Section { Name = Encoding.ASCII.GetString(b, s, 8).TrimEnd('\0'),
                VirtualSize = BitConverter.ToUInt32(b,s+8), RVA = BitConverter.ToUInt32(b,s+12),
                RawSize = BitConverter.ToUInt32(b,s+16), RawOffset = BitConverter.ToUInt32(b,s+20),
                Flags = BitConverter.ToUInt32(b,s+36) };
            if ((ulong)section.RawOffset + section.RawSize > (ulong)b.Length) throw new Exception("Truncated section");
            result.Sections.Add(section);
        }
        string[] names = { "camera_set_view_size", "camera_set_view_pos", "camera_get_view_width",
            "camera_get_view_height", "camera_get_active", "view_set_wport", "view_set_hport",
            "window_set_size", "window_set_fullscreen", "display_get_width", "display_get_height",
            "surface_resize", "application_surface", "display_set_gui_size", "YYRunnerInterface",
            "camera_apply", "gml_Script_ScreenBlit", "gml_Script_ScreenSceneFrame",
            "gml_Script_ScreenDirectPos", "gml_Script_ScreenSoftScale", "gml_Script_ScreenBlitNeeded",
            "gml_Object_Camera_Step_0", "gml_Object_Camera_Draw_64", "gml_Object_Camera_Draw_75",
            "gml_Object_DayCamera_Step_0", "gml_Script_SettingsApplyWindow",
            "gml_Object_Camera_Create_0", "gml_Object_DayCamera_Create_0", "view_hport" };
        foreach (string name in names) {
            byte[] needle = Encoding.ASCII.GetBytes(name + "\0");
            foreach (var section in result.Sections) {
                int end = (int)(section.RawOffset + section.RawSize) - needle.Length;
                for (int p = (int)section.RawOffset; p <= end; ++p) {
                    if (b[p] != needle[0]) continue;
                    bool match = true;
                    for (int k = 1; k < needle.Length; ++k) if (b[p+k] != needle[k]) { match = false; break; }
                    if (!match) continue;
                    result.Symbols.Add(new Symbol { Name = name, StringRVA = section.RVA + (uint)p - section.RawOffset });
                }
            }
        }
        var strings = new Dictionary<uint, Symbol>();
        foreach (var symbol in result.Symbols) strings[symbol.StringRVA] = symbol;
        foreach (var section in result.Sections) {
            int end = (int)(section.RawOffset + section.RawSize);
            bool executable = (section.Flags & 0x20000000) != 0;
            for (int p = (int)section.RawOffset; p + 8 <= end; ++p) {
                uint rva = section.RVA + (uint)p - section.RawOffset;
                ulong pointer = BitConverter.ToUInt64(b,p);
                Symbol symbol;
                if (pointer >= result.ImageBase && pointer - result.ImageBase <= uint.MaxValue &&
                    strings.TryGetValue((uint)(pointer-result.ImageBase), out symbol))
                    symbol.References.Add(new Reference { Kind="absolute-pointer", RVA=rva });
                // Candidate RIP-relative MOV/LEA references. These are byte scans,
                // not verified instruction boundaries; confirm with a disassembler.
                if (executable && (b[p] & 0xf8) == 0x48 && (b[p+1] == 0x8d || b[p+1] == 0x8b) &&
                    (b[p+2] & 0xc7) == 0x05) {
                    long target = (long)rva + 7 + BitConverter.ToInt32(b,p+3);
                    if (target >= 0 && target <= uint.MaxValue && strings.TryGetValue((uint)target, out symbol))
                        symbol.References.Add(new Reference { Kind="candidate-rip-relative", RVA=rva });
                }
            }
        }
        foreach(var section in result.Sections) {
            if(section.Name!=".data") continue;
            for(int p=(int)section.RawOffset;p+16<=(long)section.RawOffset+section.RawSize;p+=8) {
                ulong name=BitConverter.ToUInt64(b,p), fn=BitConverter.ToUInt64(b,p+8);
                if(name<result.ImageBase || fn<result.ImageBase) continue;
                int nameRaw=Raw(result,name-result.ImageBase), fnRaw=Raw(result,fn-result.ImageBase);
                if(nameRaw<0 || fnRaw<0 || nameRaw+4>=b.Length || b[nameRaw]!='g' || b[nameRaw+1]!='m' ||
                   b[nameRaw+2]!='l' || b[nameRaw+3]!='_') continue;
                bool code=false;
                foreach(var s in result.Sections) if((s.Flags&0x20000000)!=0 && fn-result.ImageBase>=s.RVA &&
                    fn-result.ImageBase-s.RVA<s.RawSize) { code=true; break; }
                if(!code) continue;
                int n=0; while(n<250 && nameRaw+n<b.Length && b[nameRaw+n]>=32 && b[nameRaw+n]<=126) ++n;
                if(n<5 || n==250 || nameRaw+n>=b.Length || b[nameRaw+n]!=0) continue;
                result.NativeFunctions.Add(new NativeFunction {Name=Encoding.ASCII.GetString(b,nameRaw,n),RVA=(uint)(fn-result.ImageBase)});
            }
        }
        return result;
    }
}
'@
$path = (Resolve-Path -LiteralPath $GameExe).Path
$result = [ScarecrowPE]::Read([IO.File]::ReadAllBytes($path))
$report = [ordered]@{
    Executable = [IO.Path]::GetFileName($path)
    SHA256 = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
    PE = $result
    Note = 'References are candidates, not approved hook addresses. RVAs exclude the ASLR image base.'
}
$directory = Join-Path $PSScriptRoot '..\analysis'
New-Item -ItemType Directory -Force -Path $directory | Out-Null
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath "$directory\game-report.json" -Encoding utf8
$result.Symbols | ForEach-Object {
    [pscustomobject]@{ Symbol = $_.Name; StringRVA = ('0x{0:X}' -f $_.StringRVA);
        References = ($_.References | ForEach-Object { '0x{0:X} ({1})' -f $_.RVA, $_.Kind }) -join ', ' }
} | Format-Table -AutoSize
