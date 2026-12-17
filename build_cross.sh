#!/bin/bash
# Cross-compila tutti i plugin (suite + singoli) di SpectralMangler, HyperVerb e GeoSynth
# Uso:  ./build_cross.sh            -> win + linux
#       ./build_cross.sh win        -> solo Windows (mingw-w64)
#       ./build_cross.sh linux      -> solo Linux (Docker, x86_64)
# Output: VST/win/<Progetto>/  e  VST/linux/<Progetto>/  (vst3 + clap)
set -e
VST="$(cd "$(dirname "$0")" && pwd)"
PROJECTS="SpectralMangler HyperVerb GeoSynth"   # tutti usano SpectralMangler/dpf
DPF="$VST/SpectralMangler/dpf"

build_all() {   # $1 = win|linux ; resto = variabili make
  OUT=$1; shift
  make -C "$DPF" clean >/dev/null
  make -C "$DPF/dgl" opengl "$@"
  for P in $PROJECTS; do
    echo "=== $OUT / $P ==="
    cd "$VST/$P"
    for M in plugins/*/Makefile; do
      D=$(dirname "$M"); N=$(basename "$D")
      echo "--- $N ---"
      make -C "$D" "$@" \
        DPF_TARGET_DIR="$VST/$OUT/$P" \
        DPF_BUILD_DIR="$VST/$P/build-$OUT/$N"
    done
  done
}

restore_mac() { # ricostruisce la libreria dgl nativa per le build macOS
  make -C "$DPF" clean >/dev/null
  make -C "$DPF/dgl" opengl >/dev/null
}

MODE=${1:-all}

if [ "$MODE" = "linux-inner" ]; then   # eseguito dentro Docker
  apt-get update -qq
  apt-get install -y -qq build-essential pkg-config libgl1-mesa-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libdbus-1-dev >/dev/null
  build_all linux
  exit 0
fi

if [ "$MODE" = "win" ] || [ "$MODE" = "all" ]; then
  build_all win \
    CC=x86_64-w64-mingw32-gcc CXX=x86_64-w64-mingw32-g++ \
    AR=x86_64-w64-mingw32-ar WINDRES=x86_64-w64-mingw32-windres \
    LDFLAGS="-static"
fi

if [ "$MODE" = "linux" ] || [ "$MODE" = "all" ]; then
  docker run --rm --platform linux/amd64 -v "$VST":/src debian:bookworm \
    bash /src/build_cross.sh linux-inner
fi

restore_mac
echo "Fatto. Output in $VST/win e $VST/linux"
