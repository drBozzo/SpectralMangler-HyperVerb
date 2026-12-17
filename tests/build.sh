#!/bin/bash
# Compila plugbench.  Uso:  ./build.sh [mac|win|linux]
#   mac   -> tests/bin/plugbench            (clang, architettura nativa)
#   win   -> tests/bin/plugbench.exe        (mingw-w64, da eseguire su un PC Windows)
#   linux -> tests/bin/plugbench-linux      (Docker x86_64, da eseguire su un PC Linux)
set -e
T="$(cd "$(dirname "$0")" && pwd)"
VST="$(dirname "$T")"
INC="$VST/SpectralMangler/dpf/distrho/src"     # header CLAP inclusi in DPF
mkdir -p "$T/bin"
case "${1:-mac}" in
  mac)   clang++ -std=c++17 -O2 -Wall -I"$INC" "$T/src/plugbench.cpp" -o "$T/bin/plugbench" ;;
  win)   x86_64-w64-mingw32-g++ -std=c++17 -O2 -static -I"$INC" "$T/src/plugbench.cpp" -o "$T/bin/plugbench.exe" -lpsapi ;;
  linux) docker run --rm --platform linux/amd64 -v "$VST":/src debian:bookworm bash -c \
           "apt-get update -qq && apt-get install -y -qq g++ >/dev/null && \
            g++ -std=c++17 -O2 -I/src/SpectralMangler/dpf/distrho/src /src/tests/src/plugbench.cpp -o /src/tests/bin/plugbench-linux -ldl" ;;
  *) echo "uso: $0 [mac|win|linux]"; exit 1 ;;
esac
echo "OK"
