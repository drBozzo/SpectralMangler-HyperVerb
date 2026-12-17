# Test di prestazione della suite

## Contenuto
- `src/plugbench.cpp`: host CLAP minimale e multipiattaforma che carica i plugin compilati e li misura offline.
- `build.sh`: compila plugbench per mac, win o linux.
- `run_all.sh`: esegue i test su tutti i plugin, per tutte le combinazioni delle modalità.
- `analyze.py`: produce tabelle (Markdown e LaTeX) e figure (PDF e PNG) in `results/report/`.

## Metodo (da riportare nell'articolo)
- **Cosa si misura:** i binari CLAP distribuiti. Il VST3 contiene lo stesso codice DSP, perché entrambi i formati sono generati dallo stesso wrapper DPF.
- **Istanze:** ogni misura usa un'istanza nuova del plugin, con i parametri impostati prima di `activate()`.
- **Segnale:** rumore bianco decorrelato su tutti i canali d'ingresso. GeoSynth riceve invece un accordo di 4 note.
- **Durata:** 0.5 s di riscaldamento, poi 2 s misurati.
- **Denormali:** disattivati (FTZ/DAZ), come fanno i DAW.
- **Metriche:**
  - `dsp_load_pct`: tempo medio di `process()` diviso per la durata del blocco. È il carico del thread audio.
  - `dsp_load_p99_pct`: lo stesso, calcolato sul 99° percentile.
  - `cpu_total_pct`: tempo CPU di tutti i thread del processo diviso per la durata audio. Differisce da `dsp_load_pct` quando Threads > 1.
  - `overruns_pct`: percentuale di blocchi che superano il budget real-time.
  - `ram_activate_mb` / `ram_run_mb`: RSS aggiunto dall'istanza dopo `activate()` e dopo il processing.
  - `reported_latency`: latenza dichiarata all'host (`clap.latency`).
  - `measured_latency_peak` / `_onset`: picco e inizio (−60 dB) della risposta a un impulso sul canale 0 (o a una nota per GeoSynth). Sono significativi nel preset `dry`. Nei riverberi misurano il percorso dry o il predelay.
- **Griglia:** prodotto cartesiano di tutte le modalità discrete (formati, ordine, latenza, thread, forme, ecc.) a 48 kHz con blocchi da 512 campioni. I parametri continui restano al default. Per SpectralMangler i preset sono `dry` (tutti i processi spenti) e `full` (tutti accesi).
- **Sweep:** caso peggiore (ordine 7, 64 canali) a 44.1, 48 e 96 kHz, con blocchi da 32 a 2048 campioni.
- **Hardware:** va citato quello in `results/<os>/system.txt`.

## Comandi (macOS)
```bash
cd ~/Desktop/VST/tests
chmod +x build.sh run_all.sh
./build.sh mac
./run_all.sh list            # verifica nomi dei parametri
./run_all.sh quick           # prova veloce della pipeline
./run_all.sh full            # misure per l'articolo
pip3 install pandas matplotlib tabulate
python3 analyze.py
```
Per misure pulite: alimentatore collegato, modalità a basso consumo spenta, altre applicazioni chiuse, nessun DAW aperto.

## Windows e Linux
I tempi vanno misurati su macchine native. Docker su Apple Silicon emula x86_64, quindi i tempi ottenuti così non sono pubblicabili.
- **Windows:** `./build.sh win` (sul Mac, con mingw), poi copia la cartella VST sul PC ed esegui `./run_all.sh full` da Git Bash.
- **Linux:** `./build.sh linux`, poi esegui `./run_all.sh full` sul PC Linux.

I risultati finiscono in `results/<os>-<arch>/`. `analyze.py` li confronta automaticamente.

## Validazione dei formati (opzionale)
Per i VST3 si può usare pluginval (Tracktion), per i CLAP clap-validator (free-audio). Non sono inclusi qui.
