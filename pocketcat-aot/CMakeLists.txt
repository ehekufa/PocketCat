# Native libpocketcat.so: Ran AOT program + shared raylib UI (same tools/ui_host.c
# as the desktop build). Invoked by tools/package-pocketcat-android.sh with:
#   -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake
#   -DANDROID_ABI=<abi> -DANDROID_PLATFORM=23
#   -DPOCKETCAT_GENERATED_C=<emit-c output>
#   -DPOCKETCAT_RUNTIME=<sdk>/lib/singularity/runtime
#   -DRANLANG_DIR=<ranlang checkout with third_party/raylib>
cmake_minimum_required(VERSION 3.22)
project(pocketcat C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT DEFINED POCKETCAT_GENERATED_C)
    message(FATAL_ERROR "POCKETCAT_GENERATED_C is required (singularity emit-c output)")
endif()
if(NOT DEFINED POCKETCAT_RUNTIME)
    message(FATAL_ERROR "POCKETCAT_RUNTIME is required (sdk/lib/singularity/runtime)")
endif()
if(NOT DEFINED RANLANG_DIR)
    set(RANLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ranlang")
endif()

set(POCKETCAT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# NDK ships android_native_app_glue as source, not as a prebuilt library.
if(DEFINED ANDROID_NDK)
    set(_glue "${ANDROID_NDK}/sources/android/native_app_glue")
elseif(DEFINED ENV{ANDROID_NDK_HOME})
    set(_glue "$ENV{ANDROID_NDK_HOME}/sources/android/native_app_glue")
else()
    message(FATAL_ERROR "ANDROID_NDK / ANDROID_NDK_HOME not found")
endif()
if(NOT EXISTS "${_glue}/native_app_glue.c")
    message(FATAL_ERROR "native_app_glue.c not found under ${_glue}")
endif()

add_subdirectory("${RANLANG_DIR}/third_party/raylib" raylib_build)

add_library(pocketcat SHARED
    "${POCKETCAT_GENERATED_C}"
    "${POCKETCAT_RUNTIME}/ran_runtime.c"
    "${POCKETCAT_ROOT}/tools/bridge.c"
    "${POCKETCAT_ROOT}/tools/ui_host.c"
    "${POCKETCAT_ROOT}/tools/font_data.c"
    "${_glue}/native_app_glue.c")

target_include_directories(pocketcat PRIVATE
    "${POCKETCAT_ROOT}/tools"
    "${POCKETCAT_ROOT}/include"
    "${RANLANG_DIR}/third_party/raylib/src"
    "${_glue}")

target_compile_options(pocketcat PRIVATE -Wall)

# raylib (PLATFORM=Android) carries android/log/EGL/GLESv2 via LIBS_PRIVATE.
target_link_libraries(pocketcat PRIVATE raylib)
