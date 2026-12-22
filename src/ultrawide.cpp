#include "ultrawide.hpp"
#include "ultrawide_math.hpp"
#include "camera_reader.hpp"
#include "create_event_hook.hpp"
#include "runner_value.hpp"
#include "lighting_math.hpp"

namespace {
using Address = CameraDiagnostics::Address;
using Runner::Value;
using Runner::numeric;
using Event = void(*)(void*, void*);
using GetBuiltin = void(*)(void*, int, int, Value*);
using Builtin = void(*)(Value*, void*, void*, int, Value*);
using Lookup = void*(*)(void*, int);
Address base;
unsigned targetWidth, targetHeight;
CameraLog output;
CreateEventHook night, day, render, aura;
bool fixLightMask;

bool read(Address address, void* target, unsigned long long size) {
    unsigned long long done;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), target, size, &done) && done == size;
}
Value builtinVariable(void* self, Address slot, int index) {
    Value value{0, 0, 0xFFFFFF};
    int id;
    if (read(base + slot, &id, sizeof(id)) && id >= 0 && id <= 9999)
        reinterpret_cast<GetBuiltin>(base + 0x303BD50)(self, id, index, &value);
    return value;
}
void notice(unsigned flag, const char* message) {
    static unsigned seen;
    if (!(seen & flag)) { seen |= flag; output(message); }
}
enum class SizeReport { Camera, RenderTarget, Surface, AuraSurface };
void logSize(int id, unsigned before, unsigned after, unsigned height, unsigned portBefore, unsigned portAfter,
             SizeReport report = SizeReport::Camera) {
    char buffer[256]; unsigned n = 0;
    auto text = [&](const char* s) { while (*s && n + 1 < sizeof(buffer)) buffer[n++] = *s++; };
    auto number = [&](unsigned value) {
        char digits[12]; unsigned count = 0;
        do { digits[count++] = char('0' + value % 10); value /= 10; } while (value);
        while (count) buffer[n++] = digits[--count];
    };
    if (report == SizeReport::Camera) {
        text("ULTRAWIDE camera="); number(static_cast<unsigned>(id)); text(" view=");
    } else text(report == SizeReport::RenderTarget ? "ULTRAWIDE render target=" :
        report == SizeReport::AuraSurface ? "ULTRAWIDE aura_surface=" : "ULTRAWIDE application_surface=");
    number(before); text("x"); number(height);
    if (report != SizeReport::Surface && report != SizeReport::AuraSurface) {
        text(" -> "); number(after); text("x"); number(height);
    }
    if (report == SizeReport::Camera) {
        text(" | viewport_width="); number(portBefore); text(" -> "); number(portAfter);
        text(" | Step update verified");
    } else text(report == SizeReport::RenderTarget ? " | size array verified; game applies surface size" :
        " | actual size read from runner");
    buffer[n] = 0; output(buffer);
}
void prepare(void* self, void* other) {
    // Called before and after the original Step event, on the game thread.
    Value cameraId = builtinVariable(self, 0x42772D8, 0); // view_camera[0]
    double idNumber;
    if (!numeric(cameraId, idNumber) || !(idNumber > 0 && idNumber < 2147483647)) {
        notice(1, "ULTRAWIDE waiting: world camera id unavailable or GUI camera id=0");
        return;
    }
    int id = static_cast<int>(idNumber);
    void* camera = reinterpret_cast<Lookup>(base + 0x31412B0)(reinterpret_cast<void*>(base + CameraDiagnostics::managerRva), id);
    CameraDiagnostics::View view;
    if (!camera || !read(reinterpret_cast<Address>(camera) + 0x188, &view, sizeof(view)) ||
        !CameraDiagnostics::valid(view)) {
        notice(2, "ULTRAWIDE skipped: world view unreadable or invalid"); return;
    }
    // 1366x768 in startup logs is an unconfigured room camera. Wait for the
    // actual pixel-art world view instead of modifying those placeholders.
    if (view.height > 360 || view.width > 960) {
        notice(4, "ULTRAWIDE skipped large view: waiting for configured pixel-art world view"); return;
    }
    double width = Ultrawide::widthFor(view.width, view.height, targetWidth, targetHeight);
    if (!width) {
        const double difference = view.width / view.height - static_cast<double>(targetWidth) / targetHeight;
        if (difference < -0.01 || difference > 0.01) {
            notice(8, "ULTRAWIDE skipped: special world aspect ratio"); return;
        }
        width = view.width; // Already wide: still repair the viewport if it was reset.
    }
    Value portHeight = builtinVariable(self, 0x43152F0, 0); // view_hport[0]
    double height;
    if (!numeric(portHeight, height) || !(height > 0 && height <= 16384)) {
        notice(16, "ULTRAWIDE skipped: viewport height unavailable");
        return;
    }
    const double portWidth = static_cast<unsigned>(height * targetWidth / targetHeight + 0.5);
    if (portWidth < 1 || portWidth > 16384) return;
    Value oldPort = builtinVariable(self, 0x43158D0, 0); // view_wport[0]
    double oldPortWidth;
    if (!numeric(oldPort, oldPortWidth) || !(oldPortWidth > 0 && oldPortWidth <= 16384)) {
        notice(32, "ULTRAWIDE skipped: viewport width unavailable"); return;
    }
    const bool changeCamera = width != view.width;
    const bool changePort = oldPortWidth != portWidth;
    if (!changeCamera && !changePort) return;
    Value result{0, 0, 0};
    Value args[] = {{static_cast<double>(id),0,0}, {width,0,0}, {view.height,0,0}};
    if (changeCamera) reinterpret_cast<Builtin>(base + 0x3140B90)(&result, self, other, 3, args);
    // Room viewports use the same virtual units as their render surface. Preserve
    // the height and calculate width from the actual viewport height (not screen pixels).
    Value viewportArgs[] = {{0,0,0}, {portWidth,0,0}};
    if (changePort) reinterpret_cast<Builtin>(base + 0x3141040)(&result, self, other, 2, viewportArgs);
    CameraDiagnostics::View after;
    Value actualPort = builtinVariable(self, 0x43158D0, 0);
    double actualPortWidth;
    if (!read(reinterpret_cast<Address>(camera) + 0x188, &after, sizeof(after)) ||
        after.width != width || !numeric(actualPort, actualPortWidth) || actualPortWidth != portWidth) {
        static unsigned failures;
        if (failures++ < 5) output("ULTRAWIDE Step update FAILED readback");
        return;
    }
    // Log the first changes, not a line every frame if another component keeps resetting a field.
    static unsigned changes;
    const unsigned change = changes++;
    if (change < 40 || change % 600 == 0) logSize(id, static_cast<unsigned>(view.width), static_cast<unsigned>(width),
        static_cast<unsigned>(view.height), static_cast<unsigned>(oldPortWidth), static_cast<unsigned>(actualPortWidth));
}
void traceSurface(void* self, void* other);
void clampDayRightEdge(void* self, void* other) {
    Value cameraId = builtinVariable(self, 0x42772D8, 0);
    Value roomWidth = builtinVariable(self, 0x4277318, (-2147483647 - 1));
    double id, room;
    if (!numeric(cameraId, id) || !(id > 0 && id < 2147483647) ||
        !numeric(roomWidth, room) || !(room > 0 && room <= 10000000)) return;
    auto camera = reinterpret_cast<Lookup>(base + 0x31412B0)(
        reinterpret_cast<void*>(base + CameraDiagnostics::managerRva), static_cast<int>(id));
    CameraDiagnostics::View view;
    if (!camera || !read(reinterpret_cast<Address>(camera) + 0x188, &view, sizeof(view)) ||
        !CameraDiagnostics::valid(view) || view.height > 360 || view.width > 960) return;
    const double aspect = view.width / view.height;
    const double target = static_cast<double>(targetWidth) / targetHeight;
    if (aspect < target - 0.01 || aspect > target + 0.01 || room < view.width) return;
    const double rightLimit = room - view.width;
    if (view.x <= rightLimit) return;
    Value result{0, 0, 0};
    Value args[] = {{id,0,0}, {rightLimit,0,0}, {view.y,0,0}};
    reinterpret_cast<Builtin>(base + 0x3140AF0)(&result, self, other, 3, args);
    notice(16384, "ULTRAWIDE day camera constrained to right room edge");
}
void nightStep(void* self, void* other) {
    notice(64, "ULTRAWIDE night Step reached");
    prepare(self, other); reinterpret_cast<Event>(night.original())(self, other); prepare(self, other);
    traceSurface(self, other);
}
void dayStep(void* self, void* other) {
    notice(128, "ULTRAWIDE day Step reached");
    prepare(self, other); reinterpret_cast<Event>(day.original())(self, other); prepare(self, other);
    clampDayRightEdge(self, other);
    traceSurface(self, other);
}
bool pixelWorld(void* self) {
    Value idValue = builtinVariable(self, 0x42772D8, 0);
    double id;
    if (!numeric(idValue, id) || !(id > 0 && id < 2147483647)) return false;
    auto camera = reinterpret_cast<Lookup>(base + 0x31412B0)(
        reinterpret_cast<void*>(base + CameraDiagnostics::managerRva), static_cast<int>(id));
    CameraDiagnostics::View view;
    if (!camera || !read(reinterpret_cast<Address>(camera) + 0x188, &view, sizeof(view)) ||
        !CameraDiagnostics::valid(view) || view.height > 360 || view.width > 960) return false;
    const double aspect = view.width / view.height;
    const double target = static_cast<double>(targetWidth) / targetHeight;
    return (aspect >= 1.7 && aspect <= 1.85) || (aspect >= target - 0.01 && aspect <= target + 0.01);
}
using Script = Value*(*)(void*, void*, Value*, int, Value**);
using DynamicCall = Value*(*)(void*, void*, Value*, int, int, Value**);
using ClearValue = void(*)(Value*);
bool surfaceNumber(void* self, void* other, Address slot, Value& surface, double& value) {
    int functionId;
    if (!read(base + slot, &functionId, sizeof(functionId))) return false;
    Value result(0,0,5);
    Value* args[] = {&surface};
    Value* returned = reinterpret_cast<DynamicCall>(base + 0x3039BE0)(self,other,&result,1,functionId,args);
    const bool success = returned == &result && numeric(result,value);
    reinterpret_cast<ClearValue>(base + 0x10E710)(&result);
    return success;
}
void traceSurface(void* self, void* other) {
    static unsigned calls;
    if (++calls % 60 != 0 || !pixelWorld(self)) return;
    Value surface = builtinVariable(self, 0x427E3B8, (-2147483647 - 1));
    double id, exists, width, height;
    if (!numeric(surface,id) || !(id >= 0 && id < 2147483647) ||
        !surfaceNumber(self,other,0x42765C8,surface,exists) || exists <= 0 ||
        !surfaceNumber(self,other,0x42765D8,surface,width) ||
        !surfaceNumber(self,other,0x4276448,surface,height) ||
        !(width > 0 && width <= 16384 && height > 0 && height <= 16384)) return;
    static double oldWidth, oldHeight;
    if (width != oldWidth || height != oldHeight) {
        logSize(0,static_cast<unsigned>(width),static_cast<unsigned>(width),
            static_cast<unsigned>(height),0,0,SizeReport::Surface);
        oldWidth=width; oldHeight=height;
    }
}
Value* renderTarget(void* self, void* other, Value* result, int argc, Value** argv) {
    notice(256, "ULTRAWIDE render target calculation reached");
    Value* returned = reinterpret_cast<Script>(render.original())(self, other, result, argc, argv);
    if (!returned || returned != result || !pixelWorld(self)) return returned;
    double width, height;
    if (!Runner::dimensions(read, *returned, width, height)) {
        notice(512, "ULTRAWIDE render target: return value is not a two-number size array"); return returned;
    }
    const double desired = Ultrawide::renderWidthFor(width, height, targetWidth, targetHeight);
    if (!desired || desired == width) return returned;
    int constructorId;
    if (!read(base + 0x4277958, &constructorId, sizeof(constructorId))) return returned;
    Value newWidth(desired), sameHeight(height), replacement(0, 0, 5);
    Value* args[] = {&newWidth, &sameHeight};
    // Build through the runner's @@NewGMLArray@@ builtin. Avoid changing a potentially
    // shared array in place or guessing its reference-count/copy-on-write protocol.
    Value* created = reinterpret_cast<DynamicCall>(base + 0x3039BE0)(self, other,
        &replacement, 2, constructorId, args);
    double actualWidth, actualHeight;
    if (created != &replacement || !Runner::dimensions(read, replacement, actualWidth, actualHeight) ||
        actualWidth != desired || actualHeight != height) {
        reinterpret_cast<ClearValue>(base + 0x10E710)(&replacement);
        notice(1024, "ULTRAWIDE render target: replacement array verification failed"); return returned;
    }
    reinterpret_cast<ClearValue>(base + 0x10E710)(returned);
    *returned = replacement; // Move the owned result; no C++ RValue destructor runs.
    replacement.kind = 5;
    static unsigned changes;
    if (changes++ < 10) {
        logSize(0, static_cast<unsigned>(width), static_cast<unsigned>(desired),
            static_cast<unsigned>(height), 0, 0, SizeReport::RenderTarget);
    }
    return returned;
}
bool instanceNumber(void* self, Address slot, double& out) {
    int id;
    if (!self || !read(base + slot, &id, sizeof(id)) || id < 0) return false;
    // Same vtable+8 reads as those used in aura_gpu_update for the instance fields.
    using GetMember = Value*(*)(void*, int);
    Value* member = reinterpret_cast<GetMember>(base + 0x10E630)(self, id);
    Value copy;
    return member && read(reinterpret_cast<Address>(member), &copy, sizeof(copy)) && numeric(copy,out);
}
void prepareLightMask(void* self, void* other) {
    if (!fixLightMask) return;
    notice(2048, "ULTRAWIDE aura update reached | light mask sizing enabled");
    double viewIndex, surfaceId;
    // aura_view=-1 is whole-room mode, which must retain its own surface dimensions.
    if (!instanceNumber(self,0x4279F38,viewIndex) || !instanceNumber(self,0x427A0B8,surfaceId)) {
        notice(4096, "ULTRAWIDE Aura instance fields unavailable"); return;
    }
    if (viewIndex != 0) {
        notice(8192, "ULTRAWIDE Aura whole-room or other-view mode retained"); return;
    }
    if (!(surfaceId >= 0 && surfaceId < 2147483647)) return;
    Value idValue = builtinVariable(self,0x42772D8,0);
    double cameraId;
    if (!numeric(idValue,cameraId) || !(cameraId > 0 && cameraId < 2147483647)) return;
    auto camera = reinterpret_cast<Lookup>(base + 0x31412B0)(
        reinterpret_cast<void*>(base + CameraDiagnostics::managerRva), static_cast<int>(cameraId));
    CameraDiagnostics::View view;
    if (!camera || !read(reinterpret_cast<Address>(camera)+0x188,&view,sizeof(view)) ||
        !CameraDiagnostics::valid(view)) return;
    Value surface(surfaceId);
    double exists, width, height;
    if (!surfaceNumber(self,other,0x42765C8,surface,exists) || exists <= 0 ||
        !surfaceNumber(self,other,0x42765D8,surface,width) ||
        !surfaceNumber(self,other,0x4276448,surface,height)) return;
    Ultrawide::MaskSize required;
    if (!Ultrawide::expandedAuraMask(view.width,view.height,width,height,targetWidth,targetHeight,required)) return;
    static unsigned failures;
    if (failures >= 5) return;
    logSize(0,static_cast<unsigned>(width),0,static_cast<unsigned>(height),0,0,SizeReport::AuraSurface);
    int resizeId;
    if (!read(base+0x42767E8,&resizeId,sizeof(resizeId))) return;
    Value newWidth(required.width), newHeight(required.height), result(0,0,5);
    Value* args[] = {&surface,&newWidth,&newHeight};
    reinterpret_cast<DynamicCall>(base+0x3039BE0)(self,other,&result,3,resizeId,args);
    reinterpret_cast<ClearValue>(base+0x10E710)(&result);
    double actualWidth, actualHeight;
    if (!surfaceNumber(self,other,0x42765D8,surface,actualWidth) ||
        !surfaceNumber(self,other,0x4276448,surface,actualHeight) ||
        actualWidth != required.width || actualHeight != required.height) {
        ++failures; output("ULTRAWIDE aura mask resize verification FAILED"); return;
    }
    logSize(0,static_cast<unsigned>(actualWidth),0,static_cast<unsigned>(actualHeight),0,0,SizeReport::AuraSurface);
    output("ULTRAWIDE aura mask resized and verified before original light rendering");
}
Value* auraUpdate(void* self, void* other, Value* result, int argc, Value** argv) {
    prepareLightMask(self,other);
    return reinterpret_cast<Script>(aura.original())(self,other,result,argc,argv);
}
}
void InstallUltrawide(Address imageBase, const wchar_t* config, CameraLog log) {
    base = imageBase; output = log;
    if (!GetPrivateProfileIntW(L"Display", L"Enabled", 1, config)) { output("ULTRAWIDE disabled in INI"); return; }
    if (!CameraDiagnostics::knownBuild(read, base)) { output("ULTRAWIDE disabled: EXE profile mismatch"); return; }
    targetWidth = GetPrivateProfileIntW(L"Display", L"Width", 3440, config);
    targetHeight = GetPrivateProfileIntW(L"Display", L"Height", 1440, config);
    fixLightMask = GetPrivateProfileIntW(L"Display", L"FixLightMask", 1, config) != 0;
    if (!Ultrawide::widthFor(384, 216, targetWidth, targetHeight)) {
        output("ULTRAWIDE disabled: target must have an aspect ratio between 1.85 and 3.0"); return;
    }
    auto nightCode = reinterpret_cast<unsigned char*>(base + 0x2A71350);
    auto dayCode = reinterpret_cast<unsigned char*>(base + 0x2ACA950);
    auto renderCode = reinterpret_cast<unsigned char*>(base + 0x1F19EF0);
    auto auraCode = reinterpret_cast<unsigned char*>(base + 0x176400);
    if (!CreateEventHook::matches(nightCode, CreateEventHook::Prologue::NightStep) ||
        !CreateEventHook::matches(dayCode, CreateEventHook::Prologue::DayStep) ||
        !CreateEventHook::matches(renderCode, CreateEventHook::Prologue::RenderTarget)) {
        output("ULTRAWIDE disabled: Step or render target prologue mismatch"); return;
    }
    if (!night.install(nightCode, reinterpret_cast<void*>(nightStep), CreateEventHook::Prologue::NightStep)) {
        output("ULTRAWIDE disabled: night Step hook failed"); return;
    }
    if (!day.install(dayCode, reinterpret_cast<void*>(dayStep), CreateEventHook::Prologue::DayStep)) {
        if (night.remove()) output("ULTRAWIDE disabled: day Step hook failed; startup rollback complete");
        else output("ULTRAWIDE partial install: day hook failed and night rollback failed");
        return;
    }
    if (!render.install(renderCode, reinterpret_cast<void*>(renderTarget), CreateEventHook::Prologue::RenderTarget)) {
        const bool restoredDay = day.remove(), restoredNight = night.remove();
        output(restoredDay && restoredNight ? "ULTRAWIDE disabled: render hook failed; rollback complete" :
            "ULTRAWIDE partial install: render hook failed; rollback incomplete"); return;
    }
    if (!CreateEventHook::matches(auraCode,CreateEventHook::Prologue::AuraUpdate) ||
        !aura.install(auraCode,reinterpret_cast<void*>(auraUpdate),CreateEventHook::Prologue::AuraUpdate)) {
        output("ULTRAWIDE screen hooks active; optional Aura hook installation FAILED"); return;
    }
    output("ULTRAWIDE Step, render target and Aura hooks installed | light mask size follows wide camera");
}
