#pragma once
#include "win32_min.hpp"
using CameraLog = void(*)(const char*);
void StartCameraDiagnostics(HMODULE module, const wchar_t* config, CameraLog log);
