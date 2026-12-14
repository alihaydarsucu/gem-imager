#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
#
# Builds a universal (arm64 + x86_64) OpenSSL 3 for the macOS build.
#
# SecureTransport, which Qt and curl used on macOS before, stops at TLS 1.2,
# so the app failed the handshake ("SSLHandshake failed: -9836") against
# servers that only accept TLS 1.3. With these libraries in
# Contents/Frameworks, Qt's OpenSSL TLS plugin (which macdeployqt already
# deploys) becomes the default backend, and the vendored curl links them too.
#
# Usage: build-openssl.sh <install-prefix>
# Leaves <prefix>/include and <prefix>/lib/lib{ssl,crypto}{.3.dylib,.dylib,.a}.
# The prefix is only written once the whole build has succeeded.

set -euo pipefail

OPENSSL_VERSION=3.5.10   # 3.5 is an LTS branch
OPENSSL_SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
OPENSSL_URL="https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VERSION}/openssl-${OPENSSL_VERSION}.tar.gz"
# Keep in step with CMAKE_OSX_DEPLOYMENT_TARGET in src/CMakeLists.txt
export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-11.0}"

if [ $# -ne 1 ]; then
    echo "usage: $0 <install-prefix>" >&2
    exit 2
fi
case "$1" in
    /*) PREFIX="$1" ;;
    *)  PREFIX="$PWD/$1" ;;
esac

JOBS=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)
WORK=$(mktemp -d "${TMPDIR:-/tmp}/openssl-build.XXXXXX")
trap 'rm -rf "$WORK"' EXIT

echo "-- Building OpenSSL ${OPENSSL_VERSION} (arm64 + x86_64) into ${PREFIX}"
curl -fsSL --retry 3 -o "$WORK/openssl.tar.gz" "$OPENSSL_URL"
echo "${OPENSSL_SHA256}  $WORK/openssl.tar.gz" | shasum -a 256 -c - >/dev/null

STAGE="$WORK/stage"
for arch in arm64 x86_64; do
    src="$WORK/src-$arch"
    mkdir -p "$src"
    tar -xzf "$WORK/openssl.tar.gz" -C "$src" --strip-components=1
    (
        cd "$src"
        # --prefix is the final location, so the dylibs' install names point
        # there; macdeployqt copies them into the bundle and rewrites them.
        # OPENSSLDIR stays the default /usr/local/ssl and is never used:
        # Qt reads the macOS keychain and curl is pointed at /etc/ssl/cert.pem.
        ./Configure "darwin64-${arch}-cc" shared no-tests no-docs no-apps \
            --prefix="$PREFIX" --libdir=lib >/dev/null
        make -j"$JOBS" >/dev/null
        make install_sw DESTDIR="$STAGE/$arch" >/dev/null
    )
done

A="$STAGE/arm64$PREFIX"
X="$STAGE/x86_64$PREFIX"

# One set of headers serves both slices; refuse to guess if they ever differ.
if ! diff -r "$A/include" "$X/include" >/dev/null; then
    echo "error: OpenSSL headers differ between arm64 and x86_64" >&2
    exit 1
fi

OUT="$WORK/out"
mkdir -p "$OUT/lib"
cp -R "$A/include" "$OUT/include"
for lib in libssl.3.dylib libcrypto.3.dylib libssl.a libcrypto.a; do
    lipo -create "$A/lib/$lib" "$X/lib/$lib" -output "$OUT/lib/$lib"
done
ln -s libssl.3.dylib "$OUT/lib/libssl.dylib"
ln -s libcrypto.3.dylib "$OUT/lib/libcrypto.dylib"

for lib in libssl.3.dylib libcrypto.3.dylib; do
    archs=" $(lipo -archs "$OUT/lib/$lib") "
    if [[ "$archs" != *" arm64 "* || "$archs" != *" x86_64 "* ]]; then
        echo "error: $lib is not universal (has:$archs)" >&2
        exit 1
    fi
done

# Only ever replace a directory this script made
if [ -e "$PREFIX" ]; then
    if [ ! -f "$PREFIX/VERSION" ] || [ ! -f "$PREFIX/lib/libssl.3.dylib" ]; then
        echo "error: $PREFIX exists and is not an OpenSSL prefix from this script" >&2
        exit 1
    fi
    rm -rf "$PREFIX"
fi
mkdir -p "$(dirname "$PREFIX")"
mv "$OUT" "$PREFIX"
echo "${OPENSSL_VERSION}" > "$PREFIX/VERSION"
echo "-- OpenSSL ${OPENSSL_VERSION} ready in ${PREFIX}"
