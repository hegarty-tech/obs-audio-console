#!/bin/bash
# Downloads what the plugins need to build against OBS Studio, so OBS itself never has to be built.
# Usage: scripts/fetch-obs-sdk.sh [destination]   (default: .obs-sdk in this repository)
set -euo pipefail

# To move to another OBS release, update the versions and the checksums together.
# GitHub lists each file's SHA-256 on its release page.
OBS_VERSION="33.0.3"
DEPS_VERSION="2026-10-23"
SHA_OBS_ARM="92212873b6f84c54285203cac3f846590ac00dfad76b312cf266100ff5edf0c8"
SHA_OBS_INTEL="45269723d1265563524cb3d635fe090a0b0e1104e3a2eb02ee5355bd16742903"
SHA_DEPS="6ded92c5d97f1d1b5effa07be13cc9f539826aa9c65013a15872328e39acffbf"
SHA_QT6="b216560cea8497207f9fc350c713716fb84aec6b973bb0ff8ac6add7734abad5"

GITHUB="https://github.com/obsproject"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="${1:-${ROOT}/.obs-sdk}"
STAMP="obs ${OBS_VERSION}, deps ${DEPS_VERSION}"

if [ "$(cat "${DEST}/VERSION" 2>/dev/null || true)" = "${STAMP}" ]; then
  echo "OBS SDK already up to date (${STAMP}): ${DEST}"
  exit 0
fi
# The old copy is deleted on an update, so only ever replace a folder this script made.
if [ -e "${DEST}" ] && ! grep -qs "^obs .*, deps " "${DEST}/VERSION"; then
  echo "error: ${DEST} exists but was not created by this script. Remove it or choose another folder." >&2
  exit 1
fi

mkdir -p "$(dirname "${DEST}")"
WORK="$(mktemp -d "${DEST}.tmp.XXXXXX")"
cleanup() {
  for arch in arm64 x86_64; do
    if [ -d "${WORK}/mnt-${arch}/OBS.app" ]; then
      hdiutil detach -quiet "${WORK}/mnt-${arch}" || hdiutil detach -quiet -force "${WORK}/mnt-${arch}" || true
    fi
  done
  # Never delete through a disk image that is still mounted.
  rm -rf -x "${WORK}" 2>/dev/null || true
}
trap cleanup EXIT

SDK="${WORK}/sdk"
DL="${WORK}/downloads"
mkdir -p "${DL}" "${SDK}/config" "${SDK}/deps" "${SDK}/qt6" "${SDK}/frameworks"

fetch() { # url sha256 file
  # macOS's curl can exit 0 on a 404 when --retry is set, so check for the file too.
  { curl -fsSL --retry 3 -o "${DL}/$3" "$1" && [ -s "${DL}/$3" ]; } || { echo "error: could not download $1" >&2; return 1; }
  echo "$2  ${DL}/$3" | shasum -a 256 -c - >/dev/null || {
    echo "error: checksum mismatch for $1" >&2
    return 1
  }
  echo "  $3"
}

fetch_headers() {
  git -c advice.detachedHead=false clone --quiet --depth 1 --filter=blob:none --sparse \
    --branch "${OBS_VERSION}" "${GITHUB}/obs-studio.git" "${SDK}/obs-studio" &&
    git -C "${SDK}/obs-studio" sparse-checkout set libobs frontend/api || { echo "error: could not download the OBS headers" >&2; return 1; }
  echo "  OBS headers"
}

echo "Downloading ${STAMP} (about 520 MB)..."
PIDS=()
fetch_headers & PIDS+=($!)
fetch "${GITHUB}/obs-deps/releases/download/${DEPS_VERSION}/macos-deps-${DEPS_VERSION}-universal.tar.xz" \
  "${SHA_DEPS}" deps.tar.xz & PIDS+=($!)
fetch "${GITHUB}/obs-deps/releases/download/${DEPS_VERSION}/macos-deps-qt6-${DEPS_VERSION}-universal.tar.xz" \
  "${SHA_QT6}" qt6.tar.xz & PIDS+=($!)
fetch "${GITHUB}/obs-studio/releases/download/${OBS_VERSION}/OBS-Studio-${OBS_VERSION}-macOS-Apple.dmg" \
  "${SHA_OBS_ARM}" obs-arm64.dmg & PIDS+=($!)
fetch "${GITHUB}/obs-studio/releases/download/${OBS_VERSION}/OBS-Studio-${OBS_VERSION}-macOS-Intel.dmg" \
  "${SHA_OBS_INTEL}" obs-x86_64.dmg & PIDS+=($!)
FAILED=0
for pid in "${PIDS[@]}"; do wait "${pid}" || FAILED=1; done
[ "${FAILED}" = 0 ] || { echo "error: a download failed; nothing was installed." >&2; exit 1; }

echo "Unpacking..."
tar -xJf "${DL}/deps.tar.xz" -C "${SDK}/deps"
tar -xJf "${DL}/qt6.tar.xz" -C "${SDK}/qt6"

# The official apps are single-architecture; merge their libraries so universal builds link.
for arch in arm64 x86_64; do
  mkdir "${WORK}/mnt-${arch}"
  hdiutil attach "${DL}/obs-${arch}.dmg" -quiet -nobrowse -readonly -mountpoint "${WORK}/mnt-${arch}"
done
ARM="${WORK}/mnt-arm64/OBS.app/Contents/Frameworks"
INTEL="${WORK}/mnt-x86_64/OBS.app/Contents/Frameworks"
cp -R "${ARM}/libobs.framework" "${SDK}/frameworks/"
lipo -create "${ARM}/libobs.framework/Versions/A/libobs" "${INTEL}/libobs.framework/Versions/A/libobs" \
  -output "${SDK}/frameworks/libobs.framework/Versions/A/libobs"
lipo -create "${ARM}/obs-frontend-api.dylib" "${INTEL}/obs-frontend-api.dylib" \
  -output "${SDK}/frameworks/obs-frontend-api.dylib"

# OBS generates this header when it is configured; the plugins need only these values.
cat > "${SDK}/config/obsconfig.h" <<'EOF'
#pragma once
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
EOF

echo "${STAMP}" > "${SDK}/VERSION"
rm -rf "${DEST}"
mv "${SDK}" "${DEST}"
echo "OBS SDK ready: ${DEST}"
