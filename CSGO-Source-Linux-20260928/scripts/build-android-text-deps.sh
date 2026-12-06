#!/usr/bin/env bash
set -euo pipefail
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
root=$(dirname "$repo")
: "${ANDROID_NDK_ROOT:?Set ANDROID_NDK_ROOT}"
ndk_host=${ANDROID_NDK_HOST_TAG:-linux-$(uname -m)}
[[ $ndk_host != linux-aarch64 ]] || ndk_host=linux-arm64
ndk_bin="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/$ndk_host/bin"
work="$repo/runtime/android/text-deps"
prefix="$repo/runtime/android/install"
jobs=${BUILD_JOBS:-2}
export CONFIG_SHELL="$(command -v bash)"
export CC="$ndk_bin/aarch64-linux-android30-clang"
export CXX="$ndk_bin/aarch64-linux-android30-clang++"
export AR="$ndk_bin/llvm-ar" RANLIB="$ndk_bin/llvm-ranlib"
export CFLAGS='-O2 -fPIC -fsigned-char -fno-strict-aliasing'
export CXXFLAGS="$CFLAGS"
export LDFLAGS='-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384'
export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig:$prefix/share/pkgconfig"
export PKG_CONFIG_PATH="$PKG_CONFIG_LIBDIR"
mkdir -p "$work/build" "$prefix/lib" "$prefix/include"
case ${1:-all} in
    expat) sources=(libexpat) ;;
    openssl) sources=(openssl) ;;
    textstack) sources=(freetype fribidi libffi pcre2 glib gvdb proxy-libintl harfbuzz fontconfig pixman cairo pango) ;;
    all) sources=(libexpat openssl freetype fribidi libffi pcre2 glib gvdb proxy-libintl harfbuzz fontconfig pixman cairo pango) ;;
    *) echo 'Usage: build-android-text-deps.sh [all|expat|openssl|textstack]' >&2; exit 2 ;;
esac
python3 "$root/scripts/fetch-ohos-dependency-sources.py" "$work" --only "${sources[@]}"
cmake_args=(-G Ninja "-DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake"
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_shared
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    "-DCMAKE_INSTALL_PREFIX=$prefix" "-DCMAKE_PREFIX_PATH=$prefix"
    "-DCMAKE_SHARED_LINKER_FLAGS=$LDFLAGS")
cmake_dep() {
    local name=$1 source=$2; shift 2
    cmake -S "$source" -B "$work/build/$name" "${cmake_args[@]}" "$@"
    cmake --build "$work/build/$name" --parallel "$jobs"
    cmake --install "$work/build/$name"
}
meson_dep() {
    local name=$1; shift
    if [[ ! -f "$work/build/$name/build.ninja" ]]; then
        meson setup "$work/build/$name" "$work/src/$name" --cross-file "$work/android.cross" \
            --prefix "$prefix" --libdir lib --buildtype release --default-library shared "$@"
    fi
    ninja -C "$work/build/$name" -j"$jobs"
    ninja -C "$work/build/$name" install
}
python3 - "$work/android.cross" "$ndk_bin" "$prefix" <<'PY'
from pathlib import Path
import sys
path, tools, prefix = sys.argv[1:]
Path(path).write_text(f"""[binaries]
c = '{tools}/aarch64-linux-android30-clang'
cpp = '{tools}/aarch64-linux-android30-clang++'
ar = '{tools}/llvm-ar'
strip = '{tools}/llvm-strip'
pkg-config = 'pkg-config'
[built-in options]
c_args = ['-fPIC', '-fsigned-char', '-fno-strict-aliasing']
cpp_args = ['-fPIC', '-fsigned-char', '-fno-strict-aliasing']
c_link_args = ['-Wl,-z,max-page-size=16384', '-Wl,-z,common-page-size=16384']
cpp_link_args = ['-Wl,-z,max-page-size=16384', '-Wl,-z,common-page-size=16384']
[properties]
needs_exe_wrapper = true
pkg_config_libdir = '{prefix}/lib/pkgconfig:{prefix}/share/pkgconfig'
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
""")
PY
openssl_dep() {
    mkdir -p "$work/build/openssl"
    (
        cd "$work/build/openssl"
        if [[ ! -f Makefile ]]; then
            perl "$work/src/openssl/Configure" linux-aarch64 no-shared no-tests no-module no-asm \
                --prefix="$prefix" --libdir=lib
        fi
        make -j"$jobs" SHELL="$CONFIG_SHELL" build_libs
        make SHELL="$CONFIG_SHELL" install_dev
    )
    mkdir -p "$repo/src/lib/common/androidarm64"
    cp "$work/build/openssl/libcrypto.a" "$repo/src/lib/common/androidarm64/libcrypto_client.a"
}
textstack() {
    cmake_dep freetype "$work/src/freetype" -DBUILD_SHARED_LIBS=ON -DFT_DISABLE_ZLIB=ON \
        -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON
    meson_dep fribidi -Ddocs=false -Dtests=false
    mkdir -p "$work/build/libffi"
    (
        cd "$work/build/libffi"
        if [[ ! -f Makefile ]]; then
            "$CONFIG_SHELL" "$work/src/libffi/configure" --host=aarch64-linux-android \
                --build=aarch64-unknown-linux-gnu --prefix="$prefix" --libdir="$prefix/lib" \
                --enable-shared --disable-static
        fi
        make -j"$jobs" SHELL="$CONFIG_SHELL"
        make SHELL="$CONFIG_SHELL" install
    )
    cmake_dep pcre2 "$work/src/pcre2" -DPCRE2_BUILD_TESTS=OFF -DPCRE2_BUILD_PCRE2GREP=OFF \
        -DPCRE2_BUILD_PCRE2_16=OFF -DPCRE2_BUILD_PCRE2_32=OFF -DPCRE2_SUPPORT_JIT=ON -DBUILD_SHARED_LIBS=ON
    meson_dep glib -Dintrospection=disabled -Dlibelf=disabled -Dnls=disabled -Dman=false \
        -Dtests=false -Dinstalled_tests=false -Dlibmount=disabled -Dselinux=disabled \
        -Dsysprof=disabled -Dglib_debug=disabled -Dglib_assert=false -Dglib_checks=true
    meson_dep harfbuzz -Dtests=disabled -Ddocs=disabled -Dbenchmark=disabled -Dicu=disabled \
        -Dglib=disabled -Dgobject=disabled -Dfreetype=enabled -Dcairo=disabled
    meson_dep fontconfig -Dtests=disabled -Ddoc=disabled -Ddoc-man=disabled -Dnls=disabled \
        -Dtools=disabled -Dcache-build=disabled
    meson_dep pixman -Dtests=disabled -Ddemos=disabled
    # Cairo 1.18.2 references FT_Color outside its optional SVG declarations.
    local cairo_patch="$repo/android/patches/cairo-ft-color.patch"
    if ! patch -R --dry-run -p1 -d "$work/src/cairo" < "$cairo_patch" >/dev/null 2>&1; then
        patch --batch --forward -p1 -d "$work/src/cairo" < "$cairo_patch"
    fi
    meson_dep cairo -Dtests=disabled -Dxlib=disabled -Dxcb=disabled -Dxlib-xcb=disabled \
        -Dgtk2-utils=disabled -Dgtk_doc=false -Dtee=disabled -Ddwrite=disabled -Dquartz=disabled \
        -Dspectre=disabled -Dsymbol-lookup=disabled -Dpng=disabled -Dzlib=disabled -Dglib=disabled
    meson_dep pango -Dintrospection=disabled -Ddocumentation=false -Dbuild-testsuite=false \
        -Dbuild-examples=false -Dgtk_doc=false -Dlibthai=disabled -Dsysprof=disabled -Dxft=disabled
}
case ${1:-all} in
    expat) cmake_dep expat "$work/src/libexpat/expat" -DEXPAT_BUILD_TOOLS=OFF -DEXPAT_BUILD_TESTS=OFF -DEXPAT_BUILD_EXAMPLES=OFF ;;
    openssl) openssl_dep ;;
    textstack) textstack ;;
    all)
        cmake_dep expat "$work/src/libexpat/expat" -DEXPAT_BUILD_TOOLS=OFF -DEXPAT_BUILD_TESTS=OFF -DEXPAT_BUILD_EXAMPLES=OFF
        openssl_dep
        textstack ;;
    *) echo 'Usage: build-android-text-deps.sh [all|expat|openssl|textstack]' >&2; exit 2 ;;
esac
