#!/bin/bash
# Esegue tutti i test di prestazione sui plugin compilati (CLAP).
# Uso:  bash run_all.sh [list|quick|full|mem] [nome_plugin ...]
#   mem   -> solo le misure di memoria (incluse anche in full)
#   list  -> solo l'elenco dei parametri di ogni plugin (results/<os>/params_*.txt)
#   quick -> prova veloce: solo lo sweep, 0.3 s per misura (risultati NON pubblicabili)
#   full  -> misure per l'articolo (default: 2 s per misura dopo 0.5 s di riscaldamento)
# Esempio: ./run_all.sh full Exploder HyperVerbAmbi
# Riconosce macOS, Linux e Windows (Git Bash / MSYS2) e usa i plugin di VST/<P>/bin, VST/linux/<P>, VST/win/<P>.
set -e
T="$(cd "$(dirname "$0")" && pwd)"
VST="$(dirname "$T")"
MODE="${1:-full}"; shift || true
ONLY="$*"

case "$(uname -s)" in
  Darwin)               OS=macos;   B="$T/bin/plugbench";       LOC() { echo "$VST/$1/bin/$2.clap"; } ;;
  Linux)                OS=linux;   B="$T/bin/plugbench-linux"; LOC() { echo "$VST/linux/$1/$2.clap"; } ;;
  MINGW*|MSYS*|CYGWIN*) OS=windows; B="$T/bin/plugbench.exe";   LOC() { echo "$VST/win/$1/$2.clap"; } ;;
  *) echo "sistema non riconosciuto"; exit 1 ;;
esac
[ -x "$B" ] || { echo "manca $B: esegui prima ./build.sh"; exit 1; }
R="$T/results/$OS-$(uname -m)"; mkdir -p "$R"

case "$MODE" in
  quick) TIME=(--secs 0.3 --warm 0.1) ;;
  full)  TIME=(--secs "${SECS:-2}" --warm "${WARM:-0.5}") ;;
  list|mem) TIME=() ;;
  *) echo "modo sconosciuto: $MODE"; exit 1 ;;
esac

# ---- informazioni sulla macchina (vanno citate nell'articolo) ----
{
  echo "data: $(date)"; echo "os: $OS $(uname -r) $(uname -m)"
  if [ "$OS" = macos ]; then
    sw_vers; sysctl -n machdep.cpu.brand_string; echo "core: $(sysctl -n hw.ncpu)"
    echo "ram: $(( $(sysctl -n hw.memsize) / 1073741824 )) GB"; pmset -g | grep -i -E "lowpowermode|powermode" || true
  elif [ "$OS" = linux ]; then
    grep -m1 "model name" /proc/cpuinfo; echo "core: $(nproc)"; grep MemTotal /proc/meminfo
    cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || true
  else
    wmic cpu get name 2>/dev/null || true; echo "core: $NUMBER_OF_PROCESSORS"
  fi
} > "$R/system.txt"

SR_SWEEP=44100,48000,96000
BL_SWEEP=32,64,128,256,512,1024,2048

# run <progetto> <plugin> "<argomenti griglia>" "<argomenti sweep>"
run() {
  local P=$1 N=$2 G=$3 S=$4 F
  [ -n "$ONLY" ] && [[ " $ONLY " != *" $N "* ]] && return 0
  [ "$MODE" = mem ] && return 0
  F="$(LOC "$P" "$N")"
  [ -e "$F" ] || { echo "!! $N: non trovato ($F)"; return 0; }
  echo "=== $N ==="
  "$B" "$F" --list > "$R/params_$N.txt"
  [ "$MODE" = list ] && { cat "$R/params_$N.txt"; return 0; }
  [ "$MODE" = quick ] || : > "$R/${N}_grid.csv"
  : > "$R/${N}_sweep.csv"
  # 1) tutte le combinazioni delle modalita' a 48 kHz / 512 campioni (saltato in quick)
  [ "$MODE" = quick ] || eval "\"$B\" \"$F\" --out \"$R/${N}_grid.csv\" --sr 48000 --block 512 ${TIME[*]} $G"
  # 2) caso peggiore e caso default al variare di sample rate e block size
  eval "\"$B\" \"$F\" --out \"$R/${N}_sweep.csv\" --sr $SR_SWEEP --block $BL_SWEEP ${TIME[*]} $S"
}

# mem <progetto> <plugin> "<argomenti fissi>" "<config 1>" "<config 2>" ...
# Memoria: un processo per configurazione, cosi' la misura non e' falsata da istanze precedenti.
mem() {
  local P=$1 N=$2 FIX=$3 F; shift 3
  [ -n "$ONLY" ] && [[ " $ONLY " != *" $N "* ]] && return 0
  [ "$MODE" = list ] || [ "$MODE" = quick ] && return 0
  F="$(LOC "$P" "$N")"; [ -e "$F" ] || return 0
  echo "=== $N (memoria, $# processi) ==="
  : > "$R/${N}_mem.csv"
  for C in "$@"; do
    eval "\"$B\" \"$F\" --out \"$R/${N}_mem.csv\" --sr 48000 --block 512 --secs 1 --warm 0.2 --no-latency $FIX $C" 2>/dev/null
  done
}
SM_DRY='--preset "dry|* On=0"'
SM_FULL='--preset "full|* On=1;Energy Dice=1;Phase Whisper=1;Sat Gamma=1;Pixel Min=10;Pixel Max=30;S&H Min=10;S&H Max=30;Feedback Max=30"'

# ---- SpectralMangler e plugin singoli (stessi parametri, sottoinsiemi di funzioni) ----
SM_G='--set "Bypass=0" --set "Mix=100" --axis "Input" --axis "Output Format" --axis "Latency" --axis "Threads" --preset "dry|* On=0" --preset "full|* On=1;Energy Dice=1;Phase Whisper=1;Sat Gamma=1;Pixel Min=10;Pixel Max=30;S&H Min=10;S&H Max=30;Feedback Max=30"'
SM_S='--set "Bypass=0" --set "Mix=100" --set "Input=8" --set "Output Format=8" --axis "Latency" --axis "Threads=0,1" --preset "dry|* On=0" --preset "full|* On=1;Energy Dice=1;Phase Whisper=1;Sat Gamma=1;Pixel Min=10;Pixel Max=30;S&H Min=10;S&H Max=30;Feedback Max=30"'
for N in SpectralMangler SM_Glitch SM_Blender SM_Poisson SM_Repeat SM_Transform; do
  run SpectralMangler "$N" "$SM_G" "$SM_S"
done

# ---- Exploder ----
run HyperVerb Exploder \
  '--axis "Input" --axis "Output" --axis "Latency" --axis "Ambi Order"' \
  '--set "Input=2" --set "Output=2" --set "Ambi Order=7" --axis "Latency"'

# ---- HyperVerb (stereo), HyperVerbAmbi, Reverb4D ----
# Mix=1 e Predelay=0: la risposta all'impulso misura il solo percorso wet (latenza spettrale non dichiarata)
run HyperVerb HyperVerb \
  '--set "Mix=1" --set "Predelay=0" --axis "Shape" --axis "Input" --axis "Output" --axis "Latency"' \
  '--set "Mix=1" --set "Predelay=0" --set "Shape=0" --axis "Latency"'
run HyperVerb HyperVerbAmbi \
  '--set "Mix=1" --set "Predelay=0" --axis "Shape" --axis "Input" --axis "Output" --axis "Latency" --axis "Ambi Order"' \
  '--set "Mix=1" --set "Predelay=0" --set "Shape=0" --set "Input=2" --set "Output=2" --set "Ambi Order=7" --axis "Latency"'
run HyperVerb Reverb4D \
  '--set "Mix=1" --set "Predelay=0" --axis "Shape" --axis "Input" --axis "Ambi Order"' \
  '--set "Mix=1" --set "Predelay=0" --set "Shape=0" --set "Input=2" --set "Ambi Order=7"'

# ---- memoria ----
SMC=(); for f in 0 1 2 3 4 5 6 7 8; do for pr in "$SM_DRY" "$SM_FULL"; do SMC+=("--axis \"Input=$f\" --axis \"Output Format=$f\" $pr"); done; done
for N in SpectralMangler SM_Glitch SM_Blender SM_Poisson SM_Repeat SM_Transform; do
  mem SpectralMangler "$N" '--set "Bypass=0" --set "Latency=1" --set "Threads=0"' "${SMC[@]}"
done
EXC=(); for o in 1 2 3 4 5 6 7; do for l in 0 1 2 3; do EXC+=("--axis \"Ambi Order=$o\" --axis \"Latency=$l\""); done; done
mem HyperVerb Exploder '--set "Input=2" --set "Output=2"' "${EXC[@]}"
mem HyperVerb HyperVerbAmbi '--set "Input=2" --set "Output=2"' "${EXC[@]}"
mem HyperVerb HyperVerb '' '--axis "Latency=0"' '--axis "Latency=1"' '--axis "Latency=2"' '--axis "Latency=3"'
RVC=(); for o in 1 2 3 4 5 6 7; do RVC+=("--axis \"Ambi Order=$o\""); done
mem HyperVerb Reverb4D '--set "Input=2"' "${RVC[@]}"

echo "Fatto. Risultati in $R"
[ "$MODE" = list ] || echo "Analisi: python3 $T/analyze.py"
