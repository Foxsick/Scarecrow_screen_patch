#pragma once
#include "camera_reader.hpp"
namespace Runner {
struct Value {
    union { double number; long long integer64; int integer32; unsigned long long pointer; };
    unsigned flags; int kind;
    constexpr Value(double value = 0, unsigned valueFlags = 0, int valueKind = 0)
        : number(value), flags(valueFlags), kind(valueKind) {}
};
static_assert(sizeof(Value) == 16, "GameMaker RValue ABI");
inline bool numeric(const Value& value, double& out) {
    // Verified against YYGetReal jump table at RVA 0x2F0CF2C for this runner.
    switch (value.kind & 0xFFFFFF) {
        case 0: case 13: out = value.number; return true;
        case 7: case 15: out = value.integer32; return true;
        case 10: out = static_cast<double>(value.integer64); return true;
        default: return false;
    }
}
inline bool dimensions(CameraDiagnostics::ReadMemory read, const Value& value, double& w, double& h) {
    // Layout verified in NightResApply: array kind=2, elements pointer +8, length +0x24.
    if ((value.kind & 0xFFFFFF) != 2 || !CameraDiagnostics::plausible(value.pointer)) return false;
    int count;
    unsigned long long data;
    Value elements[2];
    return read(value.pointer + 0x24, &count, sizeof(count)) && count == 2 &&
           read(value.pointer + 8, &data, sizeof(data)) && CameraDiagnostics::plausible(data) &&
           read(data, elements, sizeof(elements)) && numeric(elements[0], w) && numeric(elements[1], h) &&
           w > 0 && w <= 16384 && h > 0 && h <= 16384;
}
}
