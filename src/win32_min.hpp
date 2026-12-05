#pragma once
// Minimal Windows ABI declarations for the SDK-free diagnostic build (x64 only).
static_assert(sizeof(void*) == 8, "Build for Windows x64");
using DWORD = unsigned long;
using BOOL = int;
using UINT = unsigned int;
using HANDLE = void*;
using HMODULE = void*;
using FARPROC = void(*)();
struct SYSTEMTIME { unsigned short year, month, dayOfWeek, day, hour, minute, second, milliseconds; };
#define WINIMPORT extern "C" __declspec(dllimport)
WINIMPORT DWORD GetModuleFileNameW(HMODULE, wchar_t*, DWORD);
WINIMPORT HMODULE GetModuleHandleW(const wchar_t*);
WINIMPORT UINT GetSystemDirectoryW(wchar_t*, UINT);
WINIMPORT HMODULE LoadLibraryW(const wchar_t*);
WINIMPORT FARPROC GetProcAddress(HMODULE, const char*);
WINIMPORT BOOL DisableThreadLibraryCalls(HMODULE);
WINIMPORT DWORD GetCurrentProcessId();
WINIMPORT void GetLocalTime(SYSTEMTIME*);
WINIMPORT DWORD GetPrivateProfileIntW(const wchar_t*, const wchar_t*, int, const wchar_t*);
WINIMPORT HANDLE CreateFileW(const wchar_t*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
WINIMPORT BOOL WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
WINIMPORT BOOL CloseHandle(HANDLE);
WINIMPORT void OutputDebugStringA(const char*);
inline long InterlockedCompareExchange(volatile long* target, long desired, long expected) {
    __atomic_compare_exchange_n(target, &expected, desired, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}
inline long InterlockedExchange(volatile long* target, long value) {
    return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST);
}
WINIMPORT void Sleep(DWORD);
WINIMPORT void SetLastError(DWORD);
WINIMPORT HANDLE GetCurrentProcess();
WINIMPORT BOOL ReadProcessMemory(HANDLE, const void*, void*, unsigned long long, unsigned long long*);
WINIMPORT HANDLE CreateThread(void*, unsigned long long, DWORD(*)(void*), void*, DWORD, DWORD*);
WINIMPORT BOOL GetModuleHandleExW(DWORD, const wchar_t*, HMODULE*);
WINIMPORT void* VirtualAlloc(void*, unsigned long long, DWORD, DWORD);
WINIMPORT BOOL VirtualFree(void*, unsigned long long, DWORD);
WINIMPORT BOOL VirtualProtect(void*, unsigned long long, DWORD, DWORD*);
WINIMPORT BOOL FlushInstructionCache(HANDLE, const void*, unsigned long long);
