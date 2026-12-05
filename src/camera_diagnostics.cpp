#include "camera_diagnostics.hpp"
#include "camera_reader.hpp"
#include "ultrawide.hpp"

#if defined(SCP_NO_CRT)
// MSVC ABI marker emitted for floating point operations; no CRT routines are used.
extern "C" { int _fltused = 0; }
#endif

namespace {
using namespace CameraDiagnostics;
CameraLog output;
Address imageBase;
unsigned seconds;
unsigned interval;
Frame previous;

bool readMemory(Address address, void* target, unsigned long long size) {
    unsigned long long done = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                             target, size, &done) && done == size;
}
struct Message {
    char text[512]; unsigned length = 0;
    void add(const char* s) { while (*s && length + 1 < sizeof(text)) text[length++] = *s++; }
    void number(unsigned long long n) {
        char digits[24]; unsigned size = 0;
        do { digits[size++] = char('0' + n % 10); n /= 10; } while (n);
        while (size && length + 1 < sizeof(text)) text[length++] = digits[--size];
    }
    void signedNumber(int n) { if (n < 0) { add("-"); number(-static_cast<long long>(n)); } else number(n); }
    void decimal(float n) {
        if (n < 0) { add("-"); n = -n; }
        const auto scaled = static_cast<unsigned long long>(n * 1000.0f + 0.5f);
        number(scaled / 1000); add(".");
        const unsigned f = static_cast<unsigned>(scaled % 1000);
        if (f < 100) add("0");
        if (f < 10) add("0");
        number(f);
    }
    void flush() { text[length] = 0; output(text); }
};
bool changed(const Camera& camera) {
    for (unsigned i = 0; i < previous.count; ++i) {
        const auto& p = previous.cameras[i];
        if (p.pointer == camera.pointer && p.id == camera.id)
            return p.view.width != camera.view.width || p.view.height != camera.view.height;
    }
    return true;
}
DWORD sampleWorker(void*) {
    if (!knownBuild(readMemory, imageBase)) {
        output("CAMERA disabled: unknown EXE profile or signature mismatch; no camera memory accessed");
        return 0;
    }
    output("CAMERA profile OK | sampler=read-only | patch executes separately on the game thread");
    const unsigned iterations = seconds * 1000 / interval;
    unsigned nonempty = 0;
    for (unsigned tick = 0; tick < iterations; ++tick) {
        Frame frame;
        if (sample(readMemory, imageBase + managerRva, frame)) {
            if (frame.count) ++nonempty;
            if (frame.count != previous.count) {
                Message message; message.add("CAMERA count="); message.number(frame.count);
                message.add(" elapsed_ms="); message.number(tick * interval); message.flush();
            }
            for (unsigned i = 0; i < frame.count; ++i) {
                const auto& camera = frame.cameras[i];
                if (!changed(camera)) continue;
                Message message;
                message.add("CAMERA id="); message.signedNumber(camera.id);
                message.add(" view="); message.decimal(camera.view.width);
                message.add("x"); message.decimal(camera.view.height);
                message.add(" pos="); message.decimal(camera.view.x);
                message.add(","); message.decimal(camera.view.y);
                message.add(" active_at_sample="); message.number(camera.active ? 1 : 0);
                message.add(" elapsed_ms="); message.number(tick * interval); message.flush();
            }
            previous.count = frame.count;
            previous.truncated = frame.truncated;
            for (unsigned i = 0; i < frame.count; ++i) previous.cameras[i] = frame.cameras[i];
        }
        if (tick % (30000 / interval) == 0) {
            Message message; message.add("CAMERA sampling elapsed_ms="); message.number(tick * interval);
            message.add(" nonempty_samples="); message.number(nonempty);
            message.add(" truncated="); message.number(frame.truncated ? 1 : 0); message.flush();
        }
        Sleep(interval);
    }
    Message message; message.add("CAMERA sampling finished | nonempty_samples=");
    message.number(nonempty); message.flush();
    return 0;
}
bool gameHost() {
    wchar_t path[1024];
    unsigned n = GetModuleFileNameW(nullptr, path, 1024);
    if (!n || n >= 1024) return false;
    unsigned start = n; while (start && path[start - 1] != L'\\') --start;
    const wchar_t expected[] = L"scarecrowrun.exe";
    if (n - start != sizeof(expected) / sizeof(wchar_t) - 1) return false;
    for (unsigned i = 0; i < n - start; ++i) {
        wchar_t c = path[start + i]; if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
        if (c != expected[i]) return false;
    }
    return true;
}
}
void StartCameraDiagnostics(HMODULE module, const wchar_t* config, CameraLog log) {
    output = log;
    if (!gameHost()) { output("CAMERA skipped: host is not ScarecrowRun.exe"); return; }
    seconds = GetPrivateProfileIntW(L"Diagnostics", L"SampleSeconds", 300, config);
    if (seconds < 10 || seconds > 600) seconds = 300;
    interval = 500;
    imageBase = reinterpret_cast<Address>(GetModuleHandleW(nullptr));
    HMODULE pinned;
    if (!GetModuleHandleExW(5 /* PIN | FROM_ADDRESS */, reinterpret_cast<const wchar_t*>(module), &pinned)) {
        output("CAMERA disabled: could not pin diagnostic module"); return;
    }
    InstallUltrawide(imageBase, config, log);
    if (!GetPrivateProfileIntW(L"Diagnostics", L"CameraSampling", 1, config)) {
        output("CAMERA sampling disabled in INI"); return;
    }
    HANDLE worker = CreateThread(nullptr, 0, sampleWorker, nullptr, 0, nullptr);
    if (worker) { CloseHandle(worker); output("CAMERA sampling worker started (maximum 5 minutes by default)"); }
    else output("CAMERA disabled: CreateThread failed");
}
