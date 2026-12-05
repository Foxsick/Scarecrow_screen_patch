#include "win32_min.hpp"
#include "camera_diagnostics.hpp"

namespace {
HMODULE self;
volatile long initialized;
HMODULE realVersion;
constexpr unsigned capacity = 32768;
wchar_t configPath[capacity];
wchar_t logPath[capacity];

bool sibling(wchar_t* out, const wchar_t* name) {
    DWORD n = GetModuleFileNameW(self, out, capacity);
    if (!n || n >= capacity) return false;
    while (n && out[n - 1] != L'\\') --n;
    if (!n) return false;
    while (*name && n + 1 < capacity) out[n++] = *name++;
    out[n] = 0;
    return !*name;
}
struct Line {
    char data[1024]; unsigned count = 0;
    void text(const char* s) { while (*s && count + 1 < sizeof(data)) data[count++] = *s++; }
    void number(unsigned long long n) {
        char digits[24]; unsigned size = 0;
        do { digits[size++] = char('0' + n % 10); n /= 10; } while (n);
        while (size && count + 1 < sizeof(data)) data[count++] = digits[--size];
    }
    void flush() {
        text("\r\n"); data[count] = 0;
        OutputDebugStringA(data);
        HANDLE file = CreateFileW(logPath, 4 /* FILE_APPEND_DATA */, 3, nullptr,
                                  4 /* OPEN_ALWAYS */, 0x80, nullptr);
        if (file != reinterpret_cast<HANDLE>(-1)) {
            DWORD written; WriteFile(file, data, count, &written, nullptr); CloseHandle(file);
        }
    }
};
void cameraLog(const char* message) { Line line; line.text(message); line.flush(); }
FARPROC resolve(const char* name) {
    // Called only by exported functions, outside the loader lock.
    if (InterlockedCompareExchange(&initialized, 1, 0) == 0) {
        wchar_t systemPath[512];
        unsigned n = GetSystemDirectoryW(systemPath, 512);
        const wchar_t* suffix = L"\\version.dll";
        if (n && n < 490) {
            while (*suffix) systemPath[n++] = *suffix++;
            systemPath[n] = 0;
            realVersion = LoadLibraryW(systemPath);
        }
        if (sibling(logPath, L"ScarecrowScreenPatch.log") &&
            sibling(configPath, L"ScarecrowScreenPatch.ini")) {
            Line line;
            SYSTEMTIME time; GetLocalTime(&time);
            line.text("ScarecrowScreenPatch prototype 0.7 | PID="); line.number(GetCurrentProcessId());
            line.text(" | date="); line.number(time.year); line.text("-"); line.number(time.month);
            line.text("-"); line.number(time.day); line.text(" "); line.number(time.hour);
            line.text(":"); line.number(time.minute); line.text(":"); line.number(time.second);
            line.text(" | target=");
            const DWORD width = GetPrivateProfileIntW(L"Display", L"Width", 3440, configPath);
            const DWORD height = GetPrivateProfileIntW(L"Display", L"Height", 1440, configPath);
            line.number(width); line.text("x"); line.number(height);
            line.text(" | system version.dll="); line.text(realVersion ? "loaded" : "FAILED");
            line.text(" | mode=ultrawide prototype + camera diagnostics"); line.flush();
        }
        InterlockedExchange(&initialized, 2);
        if (configPath[0] && logPath[0]) StartCameraDiagnostics(self, configPath, cameraLog);
    } else {
        while (InterlockedCompareExchange(&initialized, 2, 2) != 2) Sleep(0);
    }
    FARPROC result = realVersion ? GetProcAddress(realVersion, name) : nullptr;
    if (logPath[0]) {
        Line line; line.text("VERSION export: "); line.text(name);
        line.text(result ? " -> system OK" : " -> MISSING"); line.flush();
    }
    if (!result) SetLastError(127 /* ERROR_PROC_NOT_FOUND */);
    return result;
}
}

// ASM tail thunks preserve the exact ABI, including undocumented exports and
// stack arguments. A proxy must cover the driver/overlay imports as well as EXE imports.
extern "C" FARPROC ScreenPatchResolveVersion(const char* name) { return resolve(name); }
extern "C" BOOL DllMain(HMODULE module, DWORD reason, void*) {
    if (reason == 1) { self = module; DisableThreadLibraryCalls(module); }
    return 1;
}
