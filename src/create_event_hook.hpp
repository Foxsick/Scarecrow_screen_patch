#pragma once
#include "win32_min.hpp"

// Only for these exact, disassembled 16/20-byte prologues. No RIP-relative
// instructions are copied. Install during startup, before events run.
class CreateEventHook {
    unsigned char* target = nullptr;
    unsigned char* bridge = nullptr;
    unsigned savedBytes = 0;
    static void jump(unsigned char* out, const void* destination) {
        out[0] = 0xFF; out[1] = 0x25;
        for (unsigned i = 2; i < 6; ++i) out[i] = 0;
        auto value = reinterpret_cast<unsigned long long>(destination);
        for (unsigned i = 0; i < 8; ++i) out[6 + i] = static_cast<unsigned char>(value >> (i * 8));
    }
public:
    enum class Prologue { Create, NightStep, DayStep, RenderTarget, AuraUpdate };
    static unsigned prefixLength(Prologue kind) { return kind == Prologue::AuraUpdate ? 20 : 16; }
    static bool matches(const unsigned char* code, Prologue kind = Prologue::Create) {
        const unsigned char expected[] = {0x48,0x89,0x5C,0x24,0x10,0x55,0x56,0x57,
            0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
        const unsigned char nightStep[] = {0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4C,
            0x24,0x08,0x55,0x53,0x56,0x57,0x41,0x54};
        const unsigned char dayStep[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,
            0x89,0x48,0x08,0x55,0x56,0x57,0x41,0x54};
        const unsigned char renderTarget[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x20,0x48,
            0x89,0x50,0x10,0x48,0x89,0x48,0x08,0x55};
        const unsigned char auraUpdate[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x20,0x4C,
            0x89,0x40,0x18,0x48,0x89,0x50,0x10,0x48,0x89,0x48,0x08,0x55};
        const unsigned char* bytes = kind == Prologue::NightStep ? nightStep :
            kind == Prologue::DayStep ? dayStep : kind == Prologue::RenderTarget ? renderTarget :
            kind == Prologue::AuraUpdate ? auraUpdate : expected;
        for (unsigned i = 0; i < prefixLength(kind); ++i) if (code[i] != bytes[i]) return false;
        return true;
    }
    void* original() const { return bridge; }
    bool install(void* address, const void* replacement, Prologue kind = Prologue::Create) {
        auto code = static_cast<unsigned char*>(address);
        if (target || !matches(code, kind)) return false;
        savedBytes = prefixLength(kind);
        bridge = static_cast<unsigned char*>(VirtualAlloc(nullptr, 4096, 0x3000, 4));
        if (!bridge) return false;
        for (unsigned i = 0; i < savedBytes; ++i) bridge[i] = code[i];
        jump(bridge + savedBytes, code + savedBytes);
        DWORD old;
        if (!VirtualProtect(bridge, 4096, 0x20, &old)) {
            VirtualFree(bridge, 0, 0x8000); bridge = nullptr; return false;
        }
        FlushInstructionCache(GetCurrentProcess(), bridge, savedBytes + 14);
        if (!VirtualProtect(code, savedBytes, 0x40, &old)) {
            VirtualFree(bridge, 0, 0x8000); bridge = nullptr; return false;
        }
        jump(code, replacement);
        for (unsigned i = 14; i < savedBytes; ++i) code[i] = 0x90;
        FlushInstructionCache(GetCurrentProcess(), code, savedBytes);
        DWORD ignored; VirtualProtect(code, savedBytes, old, &ignored);
        target = code;
        return true;
    }
    // Only during startup rollback or a single-threaded test, never while an event runs.
    bool remove() {
        if (!target) return true;
        DWORD old;
        if (!VirtualProtect(target, savedBytes, 0x40, &old)) return false;
        for (unsigned i = 0; i < savedBytes; ++i) target[i] = bridge[i];
        FlushInstructionCache(GetCurrentProcess(), target, savedBytes);
        DWORD ignored; VirtualProtect(target, savedBytes, old, &ignored);
        VirtualFree(bridge, 0, 0x8000); bridge = nullptr; target = nullptr;
        return true;
    }
};
