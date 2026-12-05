#include "create_event_hook.hpp"
#include "ultrawide_math.hpp"
#include "lighting_math.hpp"
#include <cstdio>

extern "C" long long HookFixture(long long, long long);
extern "C" long long NightStepFixture(long long, long long);
extern "C" long long DayStepFixture(long long, long long);
extern "C" long long RenderTargetFixture(long long, long long, long long, long long, long long);
extern "C" long long AuraUpdateFixture(long long, long long, long long, long long, long long);
using Fixture = long long(*)(long long, long long);
using ScriptFixture = long long(*)(long long, long long, long long, long long, long long);
CreateEventHook hook;
long long replacement(long long a, long long b) {
    return reinterpret_cast<Fixture>(hook.original())(a, b) * 2;
}
long long scriptReplacement(long long a, long long b, long long c, long long d, long long e) {
    return reinterpret_cast<ScriptFixture>(hook.original())(a,b,c,d,e) * 3;
}
int main() {
    unsigned char wrong[16] = {};
    if (CreateEventHook::matches(wrong)) return 2;
    struct Case { Fixture function; CreateEventHook::Prologue kind; };
    const Case cases[] = {{HookFixture, CreateEventHook::Prologue::Create},
        {NightStepFixture, CreateEventHook::Prologue::NightStep},
        {DayStepFixture, CreateEventHook::Prologue::DayStep}};
    for (const auto& test : cases) {
        if (test.function(7, 9) != 16) return 1;
        if (!hook.install(reinterpret_cast<void*>(test.function), reinterpret_cast<void*>(replacement), test.kind)) return 3;
        if (test.function(7, 9) != 32 || test.function(-20, 7) != -26) return 4;
        if (!hook.remove() || test.function(7, 9) != 16) return 5;
    }
    if (RenderTargetFixture(1,2,3,4,5) != 15 ||
        !hook.install(reinterpret_cast<void*>(RenderTargetFixture), reinterpret_cast<void*>(scriptReplacement),
            CreateEventHook::Prologue::RenderTarget)) return 7;
    if (RenderTargetFixture(1,2,3,4,5) != 45 || !hook.remove() || RenderTargetFixture(1,2,3,4,5) != 15) return 8;
    if (AuraUpdateFixture(1,2,3,4,5) != 15 ||
        !hook.install(reinterpret_cast<void*>(AuraUpdateFixture), reinterpret_cast<void*>(scriptReplacement),
            CreateEventHook::Prologue::AuraUpdate)) return 9;
    if (AuraUpdateFixture(1,2,3,4,5) != 45 || !hook.remove() || AuraUpdateFixture(1,2,3,4,5) != 15) return 10;
    if (Ultrawide::widthFor(383,216,3440,1440) != 516 ||
        Ultrawide::widthFor(384,216,2560,1080) != 512 ||
        Ultrawide::widthFor(320,180,3440,1440) != 430 ||
        Ultrawide::widthFor(516,216,3440,1440) != 0 ||
        Ultrawide::widthFor(383,216,1920,1080) != 0 ||
        Ultrawide::widthFor(640,480,3440,1440) != 0 ||
        Ultrawide::widthFor(383,216,3440,0) != 0 ||
        Ultrawide::renderWidthFor(2304,1296,3440,1440) != 3096 ||
        Ultrawide::renderWidthFor(1920,1080,3440,1440) != 2580 ||
        Ultrawide::renderWidthFor(3096,1296,3440,1440) != 0 ||
        Ultrawide::renderWidthFor(16384,9216,3440,1440) != 0) return 6;
    Ultrawide::MaskSize mask;
    if (!Ultrawide::expandedAuraMask(860,360,790,510,3440,1440,mask) || mask.width!=1010 || mask.height!=510) return 11;
    if (!Ultrawide::expandedAuraMask(516,216,533,366,3440,1440,mask) || mask.width!=666 || mask.height!=366) return 12;
    if (Ultrawide::expandedAuraMask(860,360,1010,510,3440,1440,mask) ||
        Ultrawide::expandedAuraMask(640,360,790,510,3440,1440,mask) ||
        Ultrawide::expandedAuraMask(0,360,790,510,3440,1440,mask) ||
        Ultrawide::expandedAuraMask(860,360,0,510,3440,1440,mask)) return 13;
    if (!Ultrawide::expandedAuraMask(860,360,1100,500,3440,1440,mask) || mask.width!=1100 || mask.height!=510) return 14;
    if (!Ultrawide::expandedAuraMask(860.125f,360,790,510,3440,1440,mask) || mask.width!=1011) return 15;
    std::puts("PASS: 16/20-byte detours, script stack arguments, rollback, camera/render sizing, padded light masks");
}
