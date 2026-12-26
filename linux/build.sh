#!/usr/bin/env bash
# Build the CardputerZero app in a Debian trixie arm64 container (Docker).
#   linux/build.sh        -> linux/build/camillia-chat-server (and .stripped)
#   linux/build.sh --deb  ...and dist/camillia-chat-server-cardputer-zero-<VERSION>_arm64.deb
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
IMAGE=camillia-chat-server-czero-build
DEB=false
[[ "${1:-}" == "--deb" ]] && DEB=true
docker build --platform linux/arm64 -q -t "$IMAGE" "$HERE" >/dev/null
docker run --rm --platform linux/arm64 -v "$ROOT":/src -w /src/linux "$IMAGE" \
  bash -c 'cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build build -j"$(nproc)" \
    && strip -o build/camillia-chat-server.stripped build/camillia-chat-server'"$($DEB && echo ' && cd build && rm -f ./*.deb && cpack -G DEB >/dev/null')"
echo "built: $HERE/build/camillia-chat-server"
if $DEB; then
  mkdir -p "$ROOT/dist"
  for deb in "$HERE"/build/camillia-chat-server-cardputer-zero-*_arm64.deb; do
    cp "$deb" "$ROOT/dist/"
    echo "packaged: dist/$(basename "$deb")"
  done
fi
