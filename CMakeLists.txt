cmake_minimum_required(VERSION 3.18)

project(d2helper VERSION 0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_BUILD_TYPE Release)

set(CMAKE_CXX_FLAGS "/DNDEBUG")
add_compile_options(/W3 /WX /Zi /wd4819 /utf-8 /D_CRT_SECURE_NO_WARNINGS)
add_compile_options(
    /O2                     # Optimize for speed
    /Ob2                    # Inline aggressively
    /Ot                     # Favor fast code
    /Oi                     # Use intrinsics
    /GL                     # Whole program optimization
    /Gy                     # Function-level linking (enables ICF)
    /Gw                     # Enable data-level COMDAT folding
    /GR-                    # Disable RTTI
    /GS-                    # No stack cookies
    /sdl-                   # turn off sdl
    /fp:fast                # Fast floating-point math
    /D_HAS_EXCEPTIONS=0
    /EHs-                   # Disable exceptions
    /EHc-                   # Disable exceptions
    /MD                     # Multithreaded DLL runtime
    /arch:SSE2              # SSE2 for 32-bit target

    /Zc:strictStrings       # Enables strict string literal conversion rules.
    /Zc:rvalueCast          # Enforces rvalue cast rules.
    /Zc:referenceBinding    # Enforces reference binding rules.
)
add_link_options(/DEBUG
    "$<$<CONFIG:Release>:/OPT:REF>"
    "$<$<CONFIG:Release>:/OPT:ICF>"
    "$<$<CONFIG:Release>:/INCREMENTAL:NO>"
    "$<$<CONFIG:Release>:/LTCG>"
)

option(WITH_REGSIM "Enable registry sandbox" ON)

add_subdirectory(D2Dll)
add_subdirectory(common)
add_subdirectory(modules)
add_subdirectory(detours)

add_library(d2helper SHARED
    DllMain.cpp
    d2helper.def
)

add_library(helper STATIC Install.cpp)

target_link_libraries(helper D2Dll common modules)
target_link_libraries(d2helper helper)

add_library(pd2helper SHARED
    DllMain.cpp
    Install.cpp
    d2helper.def
)
target_link_libraries(pd2helper D2Dll common pd2modules)

if (WITH_REGSIM)
    add_subdirectory(regsim)
    target_compile_definitions(d2helper PRIVATE REGSIM_ON)
    target_link_libraries(d2helper regsim)

    target_compile_definitions(pd2helper PRIVATE REGSIM_ON)
    target_link_libraries(pd2helper regsim)
endif()

add_subdirectory(test)
