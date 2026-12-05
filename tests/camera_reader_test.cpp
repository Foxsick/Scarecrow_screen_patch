#include "camera_reader.hpp"
#include "create_event_hook.hpp"
#include "runner_value.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>

namespace {
using namespace CameraDiagnostics;
constexpr Address arenaBase = 0x100000;
unsigned char arena[0x10000];
Address denied;
bool mutateManager;
unsigned reads;
constexpr Address dynamicArray = arenaBase + 0x400;
constexpr Address builtinArray = arenaBase + 0x800;
constexpr Address camera1 = arenaBase + 0x2000;
constexpr Address camera2 = arenaBase + 0x3000;
void put(Address address, const void* data, unsigned long long size) {
    std::memcpy(arena + (address - arenaBase), data, static_cast<size_t>(size));
}
bool readArena(Address address, void* target, unsigned long long size) {
    ++reads;
    if (address < arenaBase || address - arenaBase > sizeof(arena) ||
        size > sizeof(arena) - (address - arenaBase) ||
        (denied && address >= denied && address < denied + 0x200)) return false;
    std::memcpy(target, arena + (address - arenaBase), static_cast<size_t>(size));
    if (mutateManager && address == arenaBase) {
        mutateManager = false;
        Address replacement = dynamicArray + 8;
        put(arenaBase + 0x10, &replacement, 8);
    }
    return true;
}
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
void fixture() {
    std::memset(arena, 0, sizeof(arena)); denied = 0; mutateManager = false; reads = 0;
    Manager manager{camera1, 0, dynamicArray, builtinArray, 2, 0, -1, 0};
    put(arenaBase, &manager, sizeof(manager));
    put(dynamicArray, &camera1, 8); put(dynamicArray + 8, &camera2, 8);
    put(builtinArray, &camera1, 8); // Same camera in both arrays must be reported once.
    View v1{50, -20, 640, 360}, v2{0, 0, 1920, 1080};
    int id1 = 42, id2 = 43;
    put(camera1 + 0x188, &v1, sizeof(v1)); put(camera1 + 0x1B0, &id1, 4);
    put(camera2 + 0x188, &v2, sizeof(v2)); put(camera2 + 0x1B0, &id2, 4);
}
std::vector<unsigned char> peFile;
bool readFileImage(Address address, void* target, unsigned long long size) {
    if (address < 0x140000000ULL) return false;
    const Address rva = address - 0x140000000ULL;
    auto u16=[](size_t p) { unsigned short n; std::memcpy(&n,peFile.data()+p,2); return n; };
    auto u32=[](size_t p) { unsigned n; std::memcpy(&n,peFile.data()+p,4); return n; };
    const unsigned pe = u32(60);
    Address offset = rva;
    bool found = rva + size <= u32(pe + 24 + 60);
    const unsigned table = pe + 24 + u16(pe + 20);
    for (unsigned i = 0; !found && i < u16(pe + 6); ++i) {
        const unsigned p = table + 40 * i;
        const Address start = u32(p + 12), rawSize = u32(p + 16);
        if (rva >= start && rva - start <= rawSize && size <= rawSize - (rva - start)) {
            offset = u32(p + 20) + rva - start; found = true;
        }
    }
    if (!found || offset > peFile.size() || size > peFile.size() - offset) return false;
    std::memcpy(target, peFile.data() + offset, static_cast<size_t>(size)); return true;
}
}
int main(int argc, char** argv) {
    Frame frame;
    fixture();
    require(sample(readArena, arenaBase, frame), "normal sample");
    require(frame.count == 2 && frame.cameras[0].id == 42 && frame.cameras[0].active &&
        frame.cameras[0].view.x == 50 && frame.cameras[0].view.y == -20 &&
        frame.cameras[0].view.width == 640 && frame.cameras[1].view.height == 1080,
        "dimensions, coordinates, active camera and deduplication");
    denied = camera1;
    require(sample(readArena, arenaBase, frame) && frame.count == 1, "freed/unreadable camera skipped");
    fixture();
    View invalid{0, 0, std::numeric_limits<float>::quiet_NaN(), 360};
    put(camera1 + 0x188, &invalid, sizeof(invalid));
    require(sample(readArena, arenaBase, frame) && frame.count == 1, "NaN dimensions rejected");
    fixture(); mutateManager = true;
    require(!sample(readArena, arenaBase, frame) && frame.count == 0, "room transition discarded");
    fixture(); int invalidCapacity = 0x7fffffff; put(arenaBase + 0x20, &invalidCapacity, 4);
    require(!sample(readArena, arenaBase, frame) && reads == 1, "corrupt array capacity bounded");
    require(!knownBuild(readArena, arenaBase), "unknown executable rejected");
    fixture();
    Runner::Value sizeArray(0,0,2);
    sizeArray.pointer = arenaBase + 0x5000;
    const Address values = arenaBase + 0x6000;
    int count = 2;
    Runner::Value dimensions[] = {Runner::Value(2304), Runner::Value(1296)};
    put(sizeArray.pointer + 8, &values, 8);
    put(sizeArray.pointer + 0x24, &count, 4);
    put(values, dimensions, sizeof(dimensions));
    double w,h;
    require(Runner::dimensions(readArena,sizeArray,w,h) && w==2304 && h==1296, "runner size array layout");
    count=1; put(sizeArray.pointer+0x24,&count,4);
    require(!Runner::dimensions(readArena,sizeArray,w,h), "short size array rejected");
    count=2; put(sizeArray.pointer+0x24,&count,4);
    dimensions[0].number=std::numeric_limits<double>::quiet_NaN();
    put(values,dimensions,sizeof(dimensions));
    require(!Runner::dimensions(readArena,sizeArray,w,h), "invalid render size rejected");
    dimensions[0].kind=7; dimensions[0].integer32=2304;
    put(values,dimensions,sizeof(dimensions));
    require(Runner::dimensions(readArena,sizeArray,w,h) && w==2304, "integer size values supported");
    denied=values;
    require(!Runner::dimensions(readArena,sizeArray,w,h), "unreadable size array rejected");
    if (argc == 2) {
        std::ifstream input(argv[1], std::ios::binary);
        require(bool(input), "open game EXE for profile verification");
        input.seekg(0, std::ios::end);
        const auto fileSize = input.tellg();
        require(fileSize > 0 && fileSize < 256 * 1024 * 1024, "bounded input file size");
        peFile.resize(static_cast<size_t>(fileSize));
        input.seekg(0, std::ios::beg);
        require(bool(input.read(reinterpret_cast<char*>(peFile.data()), fileSize)), "read game file");
        require(peFile.size() > 0x4000000, "expected game file size");
        require(knownBuild(readFileImage, 0x140000000ULL), "profile matches actual EXE");
        unsigned char prologue[20];
        require(readFileImage(0x142982010ULL, prologue, 16) && CreateEventHook::matches(prologue), "actual Camera Create prologue");
        require(readFileImage(0x1429DD610ULL, prologue, 16) && CreateEventHook::matches(prologue), "actual DayCamera Create prologue");
        require(readFileImage(0x142986A00ULL, prologue, 16) &&
            CreateEventHook::matches(prologue, CreateEventHook::Prologue::NightStep), "actual Camera Step prologue");
        require(readFileImage(0x1429DFBE0ULL, prologue, 16) &&
            CreateEventHook::matches(prologue, CreateEventHook::Prologue::DayStep), "actual DayCamera Step prologue");
        require(readFileImage(0x141E7AC50ULL, prologue, 16) &&
            CreateEventHook::matches(prologue, CreateEventHook::Prologue::RenderTarget), "actual NightResTarget prologue");
        require(readFileImage(0x140170D00ULL, prologue, 20) &&
            CreateEventHook::matches(prologue, CreateEventHook::Prologue::AuraUpdate), "actual Aura GPU update prologue");
        peFile[0] = 0;
        require(!knownBuild(readFileImage, 0x140000000ULL), "modified PE rejected");
    }
    std::cout << "PASS: camera snapshots, invalid memory, bounds, NaN, room transitions and EXE profile\n";
}
