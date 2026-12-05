# Run in a separate PowerShell process. The loaded DLL remains mapped until exit.
param([string]$Dll = (Join-Path $PSScriptRoot '..\dist\version.dll'))
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class ProxyTest {
    [DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern IntPtr LoadLibraryW(string path);
    [DllImport("kernel32", CharSet=CharSet.Ansi, ExactSpelling=true)]
    public static extern IntPtr GetProcAddress(IntPtr module, string name);
    [DllImport("kernel32", EntryPoint="GetProcAddress", ExactSpelling=true)]
    public static extern IntPtr GetProcAddressOrdinal(IntPtr module, IntPtr ordinal);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet=CharSet.Unicode)]
    public delegate uint Size(string path, out uint ignored);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet=CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public delegate bool Info(string path, uint ignored, uint size, IntPtr data);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet=CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public delegate bool Query(IntPtr data, string sub, out IntPtr value, out uint size);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet=CharSet.Unicode)]
    public delegate uint SizeEx(uint flags, string path, out uint ignored);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet=CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    public delegate bool InfoEx(uint flags, string path, uint ignored, uint size, IntPtr data);
    public static void Check(string dll) {
        IntPtr proxy = LoadLibraryW(dll);
        if (proxy == IntPtr.Zero) throw new Exception("LoadLibrary failed: " + Marshal.GetLastWin32Error());
        IntPtr real = LoadLibraryW(System.IO.Path.Combine(Environment.SystemDirectory,"version.dll"));
        if (real == IntPtr.Zero || real == proxy) throw new Exception("System DLL forwarding path failed");
        string[] names = { "GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA",
            "GetFileVersionInfoExW", "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA",
            "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW", "GetFileVersionInfoW",
            "VerFindFileA", "VerFindFileW", "VerInstallFileA", "VerInstallFileW",
            "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW" };
        for (int i=0;i<names.Length;++i) {
            IntPtr address=GetProcAddress(proxy,names[i]);
            if (address==IntPtr.Zero || GetProcAddress(real,names[i])==IntPtr.Zero ||
                address!=GetProcAddressOrdinal(proxy,new IntPtr(i+1)))
                throw new Exception("Missing or mismatched export/ordinal: " + names[i]);
        }
        var size = (Size)Marshal.GetDelegateForFunctionPointer(GetProcAddress(proxy,"GetFileVersionInfoSizeW"),typeof(Size));
        var realSize = (Size)Marshal.GetDelegateForFunctionPointer(GetProcAddress(real,"GetFileVersionInfoSizeW"),typeof(Size));
        var info = (Info)Marshal.GetDelegateForFunctionPointer(GetProcAddress(proxy,"GetFileVersionInfoW"),typeof(Info));
        var realInfo = (Info)Marshal.GetDelegateForFunctionPointer(GetProcAddress(real,"GetFileVersionInfoW"),typeof(Info));
        var query = (Query)Marshal.GetDelegateForFunctionPointer(GetProcAddress(proxy,"VerQueryValueW"),typeof(Query));
        var realQuery = (Query)Marshal.GetDelegateForFunctionPointer(GetProcAddress(real,"VerQueryValueW"),typeof(Query));
        string file = System.IO.Path.Combine(Environment.SystemDirectory,"kernel32.dll");
        uint ignored, n = size(file,out ignored), expected = realSize(file,out ignored);
        if (n == 0 || n != expected) throw new Exception("Size forwarding mismatch");
        IntPtr a=Marshal.AllocHGlobal((int)n), b=Marshal.AllocHGlobal((int)n);
        try {
            if (!info(file,0,n,a) || !realInfo(file,0,n,b)) throw new Exception("Info forwarding failed");
            IntPtr va,vb; uint na,nb;
            if (!query(a,"\\",out va,out na) || !realQuery(b,"\\",out vb,out nb) || na != nb || na == 0)
                throw new Exception("Query forwarding mismatch");
            for (int i=0;i<na;++i) if(Marshal.ReadByte(va,i)!=Marshal.ReadByte(vb,i))
                throw new Exception("Version data differs");
        } finally { Marshal.FreeHGlobal(a); Marshal.FreeHGlobal(b); }
        var sizeEx=(SizeEx)Marshal.GetDelegateForFunctionPointer(GetProcAddress(proxy,"GetFileVersionInfoSizeExW"),typeof(SizeEx));
        var systemSizeEx=(SizeEx)Marshal.GetDelegateForFunctionPointer(GetProcAddress(real,"GetFileVersionInfoSizeExW"),typeof(SizeEx));
        var infoEx=(InfoEx)Marshal.GetDelegateForFunctionPointer(GetProcAddress(proxy,"GetFileVersionInfoExW"),typeof(InfoEx));
        var systemInfoEx=(InfoEx)Marshal.GetDelegateForFunctionPointer(GetProcAddress(real,"GetFileVersionInfoExW"),typeof(InfoEx));
        foreach(uint flags in new uint[]{1,2}) {
            n=sizeEx(flags,file,out ignored);
            if(n==0 || n!=systemSizeEx(flags,file,out ignored)) throw new Exception("SizeExW mismatch");
            a=Marshal.AllocHGlobal((int)n); b=Marshal.AllocHGlobal((int)n);
            try {
                // Fifth argument resides on the stack: verifies tail thunk stack preservation.
                if(!infoEx(flags,file,0,n,a) || !systemInfoEx(flags,file,0,n,b)) throw new Exception("InfoExW forwarding failed");
                IntPtr va,vb; uint na,nb;
                if(!query(a,"\\",out va,out na) || !realQuery(b,"\\",out vb,out nb) || na!=nb || na==0)
                    throw new Exception("InfoExW query mismatch");
                for(int i=0;i<na;++i) if(Marshal.ReadByte(va,i)!=Marshal.ReadByte(vb,i))
                    throw new Exception("InfoExW data differs");
            } finally { Marshal.FreeHGlobal(a); Marshal.FreeHGlobal(b); }
        }
    }
}
'@
$path = (Resolve-Path -LiteralPath $Dll).Path
[ProxyTest]::Check($path)
$log = Join-Path (Split-Path $path) 'ScarecrowScreenPatch.log'
if (!(Test-Path -LiteralPath $log)) { throw 'Diagnostic log was not created.' }
Get-Content -LiteralPath $log -Tail 1
Write-Host 'PASS: 17 exports and ordinals present; W and ExW results match system version.dll; stack arguments preserved; log created.'
