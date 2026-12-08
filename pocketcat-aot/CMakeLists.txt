# Native libpocketcat.so: Ran AOT program + shared raylib UI (same tools/ui_host.c
# as the desktop build). Mirrors games/cloudline/android/CMakeLists.txt.
# Invoked by tools/package-pocketcat-android.sh with:
#   -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake
#   -DANDROID_ABI=<abi> -DANDROID_PLATFORM=23
#   -DPOCKETCAT_GENERATED_C=<emit-c output>
#   -DPOCKETCAT_RUNTIME=<sdk>/lib/singularity/runtime
#   -DRANLANG_DIR=<ranlang checkout with third_party/raylib>
cmake_minimum_required(VERSION 3.22)
project(pocketcat LANGUAGES C)

if(NOT ANDROID OR NOT DEFINED POCKETCAT_GENERATED_C OR NOT DEFINED POCKETCAT_RUNTIME)
    message(FATAL_ERROR "Use tools/package-pocketcat-android.sh to build PocketCat")
endif()
if(NOT DEFINED RANLANG_DIR)
    set(RANLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ranlang")
endif()
set(POCKETCAT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(PLATFORM Android CACHE STRING "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory("${RANLANG_DIR}/third_party/raylib" raylib)

add_library(pocketcat SHARED
    "${POCKETCAT_GENERATED_C}"
    "${POCKETCAT_RUNTIME}/ran_runtime.c"
    "${POCKETCAT_ROOT}/tools/bridge.c"
    "${POCKETCAT_ROOT}/tools/ui_host.c"
    "${POCKETCAT_ROOT}/tools/font_data.c")

target_include_directories(pocketcat PRIVATE
    "${POCKETCAT_RUNTIME}"
    "${POCKETCAT_ROOT}/tools"
    "${POCKETCAT_ROOT}/include"
    "${RANLANG_DIR}/third_party/raylib/src")

set_target_properties(pocketcat PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_compile_options(pocketcat PRIVATE -Wall -ffp-contract=off)

# Pull the NativeActivity entry point (and its android_main) from static Raylib.
# 16 KiB mapping support is required on newer Android devices.
target_link_options(pocketcat PRIVATE
    -Wl,--undefined=ANativeActivity_onCreate
    -Wl,-z,max-page-size=16384
    -Wl,--no-undefined
    -Wl,--strip-debug)
target_link_libraries(pocketcat PRIVATE raylib dl)
