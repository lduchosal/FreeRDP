#!/bin/bash
#
# Build the SDL3 client on macOS with Kerberos (MIT krb5) and smartcard logon
# (PKINIT over PKCS#11) enabled, against Homebrew dependencies.
#
# WITH_KRB5 defaults to OFF on Apple platforms, so stock builds (including the
# Homebrew formula) can not do NLA with a smartcard. This script turns it on.
#
# Requirements:
#   brew install cmake ninja pkgconf krb5 openssl sdl3 sdl3_ttf ffmpeg \
#     jansson jpeg-turbo libusb libfido2 libcbor uriparser
#
# Usage:
#   scripts/build-macos-krb5.sh [--test] [--package]
#
#   --test     run the unit tests after the build
#   --package  install into dist/ and create a tarball of the result

set -euo pipefail

SCRIPT_PATH="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
SRC="$(cd -- "$SCRIPT_PATH/.." && pwd)"
BUILD="$SRC/build/macos-krb5"
DIST="$SRC/build/macos-krb5-dist"
# Paths compiled into the binaries. The libraries themselves are located with
# @loader_path, so the result can be extracted anywhere.
PREFIX="/opt/freerdp-krb5"

RUN_TESTS=0
PACKAGE=0
for ARG in "$@"; do
  case "$ARG" in
  --test) RUN_TESTS=1 ;;
  --package) PACKAGE=1 ;;
  *)
    echo "usage: $0 [--test] [--package]"
    exit 1
    ;;
  esac
done

for TOOL in brew cmake ninja pkg-config; do
  if ! command -v "$TOOL" >/dev/null; then
    echo "Missing $TOOL! please install and add to PATH."
    exit 1
  fi
done

BREW_PREFIX="$(brew --prefix)"
KRB5_PREFIX="$(brew --prefix krb5)"

if [ ! -f "$KRB5_PREFIX/lib/krb5/plugins/preauth/pkinit.so" ]; then
  echo "MIT krb5 with the pkinit plugin was not found, run: brew install krb5"
  exit 1
fi

export PKG_CONFIG_PATH="$KRB5_PREFIX/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

# WITH_RDPEUDP enables the experimental UDP transport (/multitransport:udp).
# CHANNEL_RDPEAR (remote credential guard) stays off: its NDR encoding assumes a
# 4 byte BOOL, which does not hold on Apple platforms (TestRdpearMessages fails).
cmake -GNinja -S "$SRC" -B "$BUILD" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DCMAKE_PREFIX_PATH="$BREW_PREFIX" \
  -DCMAKE_C_FLAGS="-ffile-prefix-map=$SRC=." \
  -DCMAKE_CXX_FLAGS="-ffile-prefix-map=$SRC=." \
  -DBUILD_SHARED_LIBS=ON \
  -DWITH_KRB5=ON \
  -DKRB5_ROOT_FLAVOUR=MIT \
  -DKRB5_ROOT_CONFIG="$KRB5_PREFIX/bin/krb5-config" \
  -DWITH_PKCS11=ON \
  -DWITH_SMARTCARD_PCSC=ON \
  -DWITH_INTERNAL_RC4=ON \
  -DWITH_INTERNAL_MD4=ON \
  -DWITH_INTERNAL_MD5=ON \
  -DCHANNEL_RDPEAR=OFF \
  -DCHANNEL_RDPEWA=ON \
  -DWITH_RDPEUDP=ON \
  -DWITH_X11=OFF \
  -DWITH_SERVER=OFF \
  -DWITH_PLATFORM_SERVER=OFF \
  -DWITH_SAMPLE=OFF \
  -DWITH_CLIENT_SDL=ON \
  -DWITH_CLIENT_SDL2=OFF \
  -DWITH_CLIENT_SDL3=ON \
  -DWITH_MANPAGES=OFF \
  -DWITH_WEBVIEW=OFF \
  -DWITH_JPEG=ON \
  -DBUILD_TESTING=ON

cmake --build "$BUILD"

"$BUILD/client/SDL/SDL3/sdl-freerdp" /buildconfig | tr ' ' '\n' | grep -E '^WITH_(KRB5|PKCS11|SMARTCARD_PCSC)='

if [ $RUN_TESTS -ne 0 ]; then
  ctest --test-dir "$BUILD" --output-on-failure -j "$(sysctl -n hw.ncpu)"
fi

if [ $PACKAGE -ne 0 ]; then
  VERSION="$("$BUILD/client/SDL/SDL3/sdl-freerdp" /version | sed -E 's/.*version ([^ ]+).*/\1/')"
  NAME="freerdp-$VERSION-macos-$(uname -m)-krb5"

  rm -rf "$DIST"
  cmake --install "$BUILD" --prefix "$DIST/$NAME" >/dev/null
  rm -rf "$DIST/$NAME/include" "$DIST/$NAME/lib/cmake" "$DIST/$NAME/lib/pkgconfig"
  cp "$SRC/LICENSE" "$DIST/$NAME/"
  cp "$SRC/docs/README.macos-krb5.md" "$DIST/$NAME/README.md"

  tar -C "$DIST" -czf "$DIST/$NAME.tar.gz" "$NAME"
  echo "created $DIST/$NAME.tar.gz"
fi
