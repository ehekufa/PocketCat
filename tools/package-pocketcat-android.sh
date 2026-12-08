#!/usr/bin/env bash
# Build the PocketCat Android APK: Ran AOT + shared raylib UI in a NativeActivity.
# Full pipeline: embed font -> emit-c -> cross-compile raylib+program per ABI ->
# gradle assembleDebug -> apksigner/zipalign verify -> output.apk.
#
# Usage: tools/package-pocketcat-android.sh <installed-sdk-directory> <output.apk>
# Env: ANDROID_HOME or ANDROID_SDK_ROOT (required),
#      ANDROID_NDK_HOME/ANDROID_NDK_ROOT (default: $SDK/ndk/27.2.12479018),
#      GRADLE (default: gradle), PYTHON (default: python3).
set -euo pipefail
if [[ $# != 2 ]]; then
    printf 'Usage: %s <installed-sdk-directory> <output.apk>\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
sdk=$(cd -- "$1" && pwd -P)
parent=$(cd -- "$(dirname -- "$2")" && pwd -P)
output=$parent/$(basename -- "$2")
[[ $output == *.apk && ! -d $output && ! -L $output ]] || {
    printf 'Expected an .apk output path\n' >&2; exit 2; }
[[ -x $sdk/bin/singularity ]] || { printf 'Install Singularity first\n' >&2; exit 2; }

android_sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}
[[ -n $android_sdk ]] || { printf 'Set ANDROID_HOME or ANDROID_SDK_ROOT\n' >&2; exit 2; }
ndk=${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-$android_sdk/ndk/27.2.12479018}}
toolchain=$ndk/build/cmake/android.toolchain.cmake
[[ -f $toolchain ]] || { printf 'Android NDK toolchain not found: %s\n' "$toolchain" >&2; exit 2; }
export ANDROID_HOME=$android_sdk
build_tools=$android_sdk/build-tools/35.0.0
python=${PYTHON:-python3}
ranlang_dir=${RANLANG_DIR:-$root/ranlang}
[[ -f $ranlang_dir/third_party/raylib/CMakeLists.txt ]] || {
    printf 'ranlang checkout with third_party/raylib not found: %s\n' "$ranlang_dir" >&2
    exit 2; }

work=$(mktemp -d "$parent/.pocketcat-android.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# 1. Font as a C array (same bytes on every platform).
"$python" "$root/tools/embed_font.py" "$root/assets/font.ttf" "$root/tools/font_data.c"

# 2. Ran program -> C11 (uses include/bridge.h declarations).
"$sdk/bin/singularity" emit-c "$root/main.rn" -o "$work/generated.c"

# 3. Cross-compile libpocketcat.so for both ABIs (raylib Android + NativeActivity glue).
for abi in arm64-v8a x86_64; do
    cmake -S "$root/pocketcat-aot" -B "$work/$abi" \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DANDROID_ABI="$abi" \
        -DANDROID_PLATFORM=23 -DCMAKE_BUILD_TYPE=MinSizeRel \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DPOCKETCAT_GENERATED_C="$work/generated.c" \
        -DPOCKETCAT_RUNTIME="$sdk/lib/singularity/runtime" \
        -DRANLANG_DIR="$ranlang_dir"
    cmake --build "$work/$abi" --parallel
    mkdir -p "$work/libs/$abi"
    cp -- "$work/$abi/libpocketcat.so" "$work/libs/$abi/"
done

# 4. Package the debug APK (NativeActivity, no Java sources).
"${GRADLE:-gradle}" -p "$root" --no-daemon --console=plain \
    "-PpocketcatBuildDir=$work/build" "-PpocketcatLibs=$work/libs" \
    :pocketcat-aot:assembleDebug
apk=$work/build/outputs/apk/debug/pocketcat-aot-debug.apk
[[ -s $apk ]] || {
    printf 'Gradle did not produce %s\n' "$apk" >&2
    find "$work/build/outputs" -name '*.apk' >&2
    exit 1; }

# 5. Verify signature and alignment.
"$build_tools/apksigner" verify "$apk" || {
    printf 'APK signature verification failed\n' >&2; exit 1; }
"$build_tools/zipalign" -c -P 16 4 "$apk" || {
    printf 'APK ZIP alignment verification failed\n' >&2; exit 1; }

bytes=$(wc -c < "$apk")
if (( bytes < 1000000 || bytes > 25000000 )); then
    printf 'PocketCat APK size %s bytes outside 1-25 MB sanity range\n' "$bytes" >&2
    exit 1
fi
mv -f -- "$apk" "$output"
printf 'PocketCat Android: %s bytes\n%s\n' "$bytes" "$output"
