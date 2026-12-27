#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

VERSION="$(grep -E '^#define STARBOOT_VERSION_STR' Version.h | sed -E 's/.*"([^"]+)".*/\1/')"
if [[ -z "$VERSION" ]]; then
  echo "ERROR: Could not extract STARBOOT_VERSION_STR from Version.h" >&2
  exit 1
fi

echo "=== StarBoot v${VERSION} Build, Test & Zero-Dep PE Audit ==="

# 1. Run native C++17 core unit tests
mkdir -p build dist
echo "[1/5] Running native C++17 unit tests..."
g++ -std=c++17 -O2 -Wall -Wextra -o build/test_core tests/test_core.cpp
./build/test_core

COMMON_FLAGS=(
  -std=c++17 -O2 -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -municode
  -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-cast-function-type
  -static -static-libgcc -static-libstdc++ -s -mwindows
)
LIBS=(
  -lkernel32 -luser32 -lgdi32 -ladvapi32 -lshell32 -lcomctl32 -lcomdlg32 -lshlwapi -lole32
)

# 2. Cross-compile x64
echo "[2/5] Cross-compiling StarBoot v${VERSION} (x64)..."
x86_64-w64-mingw32-windres -i manifest.rc -O coff -o build/app-x64.res
x86_64-w64-mingw32-g++ "${COMMON_FLAGS[@]}" \
  -o "dist/StarBoot-v${VERSION}-x64.exe" StarBoot.cpp build/app-x64.res "${LIBS[@]}"

# 3. Cross-compile x86
echo "[3/5] Cross-compiling StarBoot v${VERSION} (x86)..."
i686-w64-mingw32-windres -i manifest.rc -O coff -o build/app-x86.res
i686-w64-mingw32-g++ "${COMMON_FLAGS[@]}" \
  -o "dist/StarBoot-v${VERSION}-x86.exe" StarBoot.cpp build/app-x86.res "${LIBS[@]}"

# 4. PE Import Table Audit (Zero non-system DLL dependencies!)
echo "[4/5] Auditing PE import tables..."
ALLOWED_DLLS='^(KERNEL32|USER32|GDI32|ADVAPI32|SHELL32|COMCTL32|COMDLG32|SHLWAPI|OLE32|msvcrt|MSVCRT)\.dll$'
for exe in "dist/StarBoot-v${VERSION}-x64.exe" "dist/StarBoot-v${VERSION}-x86.exe"; do
  echo "  Checking $exe:"
  IMPORTS="$(x86_64-w64-mingw32-objdump -p "$exe" | awk '/DLL Name:/ {print $3}')"
  echo "$IMPORTS" | sed 's/^/    - /'
  BAD="$(echo "$IMPORTS" | grep -Evi "$ALLOWED_DLLS" || true)"
  if [[ -n "$BAD" ]]; then
    echo "ERROR: Forbidden non-system DLL imports found in $exe:" >&2
    echo "$BAD" >&2
    exit 1
  fi
done
echo "  PE zero-dependency import audit PASSED for x64 and x86!"

# 5. Package Portable ZIPs + SHA256SUMS.txt
echo "[5/5] Packaging portable ZIPs and SHA256SUMS.txt..."
rm -f "dist/StarBoot-v${VERSION}-portable-x64.zip" "dist/StarBoot-v${VERSION}-portable-x86.zip" "dist/SHA256SUMS.txt"
(
  cd dist
  cp "../README.md" .
  zip -q -9 "StarBoot-v${VERSION}-portable-x64.zip" "StarBoot-v${VERSION}-x64.exe" README.md
  zip -q -9 "StarBoot-v${VERSION}-portable-x86.zip" "StarBoot-v${VERSION}-x86.exe" README.md
  rm -f README.md
  sha256sum "StarBoot-v${VERSION}-x64.exe" \
            "StarBoot-v${VERSION}-x86.exe" \
            "StarBoot-v${VERSION}-portable-x64.zip" \
            "StarBoot-v${VERSION}-portable-x86.zip" > SHA256SUMS.txt
  cat SHA256SUMS.txt
)

echo "=== BUILD COMPLETE (v${VERSION}) ==="
