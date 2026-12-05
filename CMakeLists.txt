cmake_minimum_required(VERSION 3.20)
project(ScarecrowScreenPatch VERSION 0.7.0 LANGUAGES CXX ASM)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "ScarecrowScreenPatch requires a Windows x64 toolchain")
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(FATAL_ERROR "Use CLion bundled MinGW or Clang (atomic builtins required)")
endif()

add_library(ScarecrowScreenPatch SHARED src/diagnostic.cpp src/camera_diagnostics.cpp
    src/ultrawide.cpp src/ultrawide.hpp src/ultrawide_math.hpp src/create_event_hook.hpp src/runner_value.hpp src/lighting_math.hpp
    src/camera_diagnostics.hpp src/camera_reader.hpp src/win32_min.hpp src/version_thunks.S src/version.def)
target_compile_features(ScarecrowScreenPatch PRIVATE cxx_std_17)
target_compile_options(ScarecrowScreenPatch PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Werror;-fno-exceptions;-fno-rtti>")
target_link_libraries(ScarecrowScreenPatch PRIVATE kernel32)
if(MINGW)
    # Keep the prototype deployable without copying MinGW runtime DLLs into the game.
    target_link_options(ScarecrowScreenPatch PRIVATE -static-libgcc -static-libstdc++)
endif()
set_target_properties(ScarecrowScreenPatch PROPERTIES
    PREFIX "" OUTPUT_NAME "version"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist")
add_custom_command(TARGET ScarecrowScreenPatch POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/ScarecrowScreenPatch.ini"
        "$<TARGET_FILE_DIR:ScarecrowScreenPatch>/ScarecrowScreenPatch.ini")

include(CTest)
if(BUILD_TESTING)
    find_program(POWERSHELL_EXECUTABLE NAMES pwsh powershell REQUIRED)
    add_test(NAME DiagnosticProxy COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile
        -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/Test-Diagnostic.ps1"
        -Dll "$<TARGET_FILE:ScarecrowScreenPatch>")
    add_executable(CameraReaderTest tests/camera_reader_test.cpp)
    target_compile_features(CameraReaderTest PRIVATE cxx_std_17)
    target_include_directories(CameraReaderTest PRIVATE src)
    if(MINGW)
        target_link_options(CameraReaderTest PRIVATE -static-libgcc -static-libstdc++)
        get_filename_component(TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        if(EXISTS "${TOOLCHAIN_BIN}/libwinpthread-1.dll")
            add_custom_command(TARGET CameraReaderTest POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${TOOLCHAIN_BIN}/libwinpthread-1.dll" "$<TARGET_FILE_DIR:CameraReaderTest>")
        endif()
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../ScarecrowRun.exe")
        add_test(NAME CameraReader COMMAND CameraReaderTest "${CMAKE_CURRENT_SOURCE_DIR}/../ScarecrowRun.exe")
    else()
        add_test(NAME CameraReader COMMAND CameraReaderTest)
    endif()
    add_executable(CreateHookTest tests/create_hook_test.cpp tests/hook_fixture.S)
    target_compile_features(CreateHookTest PRIVATE cxx_std_17)
    target_include_directories(CreateHookTest PRIVATE src)
    target_link_libraries(CreateHookTest PRIVATE kernel32)
    add_test(NAME CreateHook COMMAND CreateHookTest)
endif()
