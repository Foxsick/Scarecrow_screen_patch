#pragma once

namespace CameraDiagnostics {
using Address = unsigned long long;
using ReadMemory = bool(*)(Address, void*, unsigned long long);
constexpr Address managerRva = 0x41CBEB8;
constexpr unsigned maxCameras = 64;

struct Manager {
    Address active, unknown, dynamic, builtin;
    int capacity, unknown2, cachedIndex, padding;
};
static_assert(sizeof(Manager) == 0x30, "Unexpected manager layout");
struct View { float x, y, width, height; };
struct Camera { Address pointer; int id; View view; bool active; };
struct Frame { Camera cameras[maxCameras]; unsigned count = 0; bool truncated = false; };

inline bool plausible(Address p) { return p >= 0x10000 && p < 0x0000800000000000ULL; }
inline bool valid(const View& v) {
    // Comparisons also reject NaN/Inf. Only diagnostics: never write these fields.
    return v.x >= -10000000 && v.x <= 10000000 && v.y >= -10000000 && v.y <= 10000000 &&
           v.width > 0 && v.width <= 100000 && v.height > 0 && v.height <= 100000;
}
inline void addCamera(ReadMemory read, Address pointer, Address active, Frame& frame) {
    if (!plausible(pointer)) return;
    for (unsigned i = 0; i < frame.count; ++i) if (frame.cameras[i].pointer == pointer) return;
    if (frame.count == maxCameras) { frame.truncated = true; return; }
    Camera camera;
    camera.pointer = pointer; camera.active = pointer == active;
    if (!read(pointer + 0x188, &camera.view, sizeof(camera.view)) || !valid(camera.view) ||
        !read(pointer + 0x1B0, &camera.id, sizeof(camera.id))) return;
    frame.cameras[frame.count++] = camera;
}
inline bool sample(ReadMemory read, Address manager, Frame& frame) {
    frame.count = 0; frame.truncated = false;
    Manager before;
    if (!read(manager, &before, sizeof(before)) || before.capacity < 0 || before.capacity > 4096)
        return false;
    addCamera(read, before.active, before.active, frame);
    for (unsigned i = 0; i < 9; ++i) {
        Address pointer;
        if (plausible(before.builtin) && read(before.builtin + i * 8, &pointer, sizeof(pointer)))
            addCamera(read, pointer, before.active, frame);
    }
    // Built-in views and recently allocated cameras come before old room templates.
    for (unsigned remaining = static_cast<unsigned>(before.capacity); remaining; --remaining) {
        Address pointer;
        if (plausible(before.dynamic) && read(before.dynamic + (remaining - 1) * 8, &pointer, sizeof(pointer)))
            addCamera(read, pointer, before.active, frame);
        if (frame.count == maxCameras) { frame.truncated = true; break; }
    }
    Manager after;
    // A room transition can replace the arrays during a sample: discard that sample.
    if (!read(manager, &after, sizeof(after)) || before.dynamic != after.dynamic ||
        before.builtin != after.builtin || before.capacity != after.capacity) {
        frame.count = 0; return false;
    }
    return true;
}

inline bool knownBuild(ReadMemory read, Address base) {
    unsigned short mz;
    unsigned pe;
    if (!read(base, &mz, 2) || mz != 0x5A4D || !read(base + 60, &pe, 4) || pe > 4096) return false;
    unsigned signature, stamp, imageSize;
    unsigned short machine;
    if (!read(base + pe, &signature, 4) || signature != 0x4550 ||
        !read(base + pe + 4, &machine, 2) || machine != 0x8664 ||
        !read(base + pe + 8, &stamp, 4) || stamp != 0x6B0608B5 ||
        !read(base + pe + 80, &imageSize, 4) || imageSize != 0x04718000) return false;
    const unsigned char expected[] = {0x48,0x8D,0x15,0xC3,0xE7,0xFF,0xFF,0x41,
        0xB8,0x03,0,0,0,0x48,0x8D,0x0D,0xFE,0x93,0x87,0,0xE8,0xA1,0x2F,0xFF};
    unsigned char actual[sizeof(expected)];
    if (!read(base + 0x302BA56, actual, sizeof(actual))) return false;
    for (unsigned i = 0; i < sizeof(expected); ++i) if (actual[i] != expected[i]) return false;
    const unsigned char lookup[] = {0x4C,0x63,0x49,0x28,0x4C,0x8B,0xD1,0x41,
        0x83,0xF9,0xFF,0x74,0x15,0x48,0x8B,0x41,0x10,0x4A,0x8B,0x04,0xC8,0x48,0x85,0xC0};
    if (!read(base + 0x302A940, actual, sizeof(actual))) return false;
    for (unsigned i = 0; i < sizeof(lookup); ++i) if (actual[i] != lookup[i]) return false;
    return true;
}
}
