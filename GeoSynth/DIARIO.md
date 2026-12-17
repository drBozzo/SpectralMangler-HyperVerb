# GeoSynth — Diario di progetto

Registro cronologico di idee, decisioni, ricerche e problemi. Aggiornato a ogni sessione di lavoro.
Documenti collegati: `SPEC.md` (specifiche), `BIBLIOGRAFIA.md` (letteratura).

Legenda: **[D]** decisione · **[P]** proposta da confermare · **[R]** ricerca · **[!]** criticità · **[✓]** fatto

---

## 2026-11-25

### Concept iniziale
- Synth VST3/CLAP nativo, ambisonico di 7° ordine (64 ch, ACN/SN3D).
- Idea: la morfologia di un terreno sferico definisce **contemporaneamente** sorgente sonora e distribuzione spaziale; la sfera è lo spazio acustico 3D.
- Osservazione chiave: il terreno espanso in armoniche sferiche fino a l=7 *è* un pattern ambisonico → l ≤ 7 = spazio, l > 7 = timbro.

### Criticità individuate
- **[!]** Risoluzione del 7° ordine ≈ 20–25°: le feature più strette sono spazialmente sfocate.
- **[!]** Un segnale mono × pattern direzionale non viene percepito come sorgente estesa: servono segnali **decorrelati** per regione.
- **[!]** Il motore che genera il suono andava definito (risolto con le celle).
- **[!]** CPU: encoding per campione; le trasformate vanno fatte a control-rate.

### Motori valutati
- A. Wave terrain sferica (orbite sulla sfera).
- B. Sfera modale (Yₙᵐ = modi; il terreno rompe la degenerazione in m).
- C. Granulare "geologico".
- **[D]** Architettura finale a **celle esagonali come voci** (sintesi della proposta dell'utente con A e C).

### Celle e mappatura
- **[D]** Griglia di Goldberg GP(3,0): **92 celle** (12 pentagoni inevitabili), diametro equivalente ≈ 24°.
- **[D]** Il terreno viene da algoritmi di generazione (immagini/videogame) e si legge come "campioni".
- **[D]** Mappatura dei descrittori: altezza → volume; numero di picchi → componenti; altezza del picco → ampiezza della parziale; pendenza → tilt; acutezza delle vette → banda/Q; rugosità → rumore/inarmonicità; anisotropia → modulazione/spread.
- **[D]** Wavetable letta da un'**orbita chiusa** attorno al centro della cella (periodica per costruzione).
- **[D]** Encoding: matrice 92×64 precalcolata; le voci sono naturalmente decorrelate → sorgenti estese.

### MIDI
- **[D]** Il timbro è definito su tutta la sfera; il MIDI sceglie **cosa ascoltare**.
- **[D]** Canale 1 = pitch, canale 2 = modalità (latch/hold); ogni nota del ch1 usa la selezione attiva al suo note-on.
- **[D]** Focus (az/el) automatizzabile; keymap di 128 voci per canale.
- **[D]** Modalità: Single, Cluster (con onset ritardato per anello), Random, Ridge, Isoipsa, Bacino, Fascia, Emisfero, Pianeta.
- **[!]** Correzione: il MIDI ha 16 canali × 128 note, non 128 canali.
- **[!]** Il sidechain è un bus audio, non MIDI → non si può usare per la mappatura delle note.

### Pitch
- **[D]** Mappatura radiale: distanza picco–centro → frequenza (centro grave, bordo acuto), in variante armonica o inarmonica.
- **[D]** Centro di riferimento: geometrico oppure baricentro dei picchi; picchi equidistanti → lieve detune.
- **[D]** Sorgente di f0 per voce di keymap: fisso / nota→scala / terreno. Accordature: Scala + MTS-ESP.

### Terreno: editing ed evoluzione
- **[D]** Editing statico (pennelli, editing per cella, copia/incolla).
- **[D]** Evoluzione autonoma: tettonica (placche Voronoi + polo di Eulero), erosione termica e idraulica, drift del noise 4D; velocità impostabile + freeze.
- **[D]** Riproducibilità: snapshot + seed + parametri, tempo legato al transport, passo fisso, PRNG counter-based, checkpoint per il seek. Modalità **Project** / **Live** + **Bake**.
- **[D]** Simulazione in un worker thread del plugin (non nella UI).

### Sidechain (opzionale)
- **[P]** Controllo (envelope follower → focus/raggio/velocità) oppure eccitazione (terreno come banco di risonatori).

### UI
- **[D]** Sfera 3D navigabile + **zoom cella** (proiezione gnomonica, isoipse, anelli del pitch, descrittori live, celle vicine sbiadite).

### File e struttura
- **[✓]** Cartella `VST/GeoSynth` creata.
- **[✓]** `SPEC.md` scritto.
- **[✓]** VST3 a 7° ordine: verificato su HyperVerbAmbi (DPF, 64 I/O, funziona). Configurazione riportata in SPEC §13.

### Ricerca bibliografica
- **[R]** `BIBLIOGRAFIA.md` creato: ambisonico, griglie sferiche, generazione terreno, analisi morfologica, wave terrain, sorgenti estese, PRNG.
- **[!]** Correzione alla spec: i 92 centri non sono un 14-design → vanno bene per l'encoding, non come quadratura. La SH-transform del terreno si fa sulla mesh fine con pesi d'area.
- **[!]** DOI non verificati: Cordonnier 2016, Pihlajamäki 2014.

### Analisi di Stuart James (tesi 2015, ICMC 2014, paper AEP/DBAP 2015)
- **[R]** Il lavoro più vicino: terreno 2D + traiettoria → distribuzione dei bin FFT sugli altoparlanti (Model A: traiettoria → posizione; Model B: terreno come funzione di processamento spettrale per altoparlante). AEP/DBAP, Max/MSP.
- **[R]** Differenze di GeoSynth (utili per la tesi): sfera nativa, sintesi per cella, descrittori geomorfologici, evoluzione fisica, HOA di 7° ordine. James non fa valutazioni percettive → **spazio per test d'ascolto**.
- **[!]** Il testo completo della tesi (capitoli 3–6) non è stato letto: servirebbe il PDF integrale.
- **[P]** Da integrare nella SPEC (in attesa di conferma):
  - normalizzazione dell'energia nelle modalità multi-cella (es. guadagno ∝ 1/√celle attive), perché lui osserva +12 dB sommando 4 altoparlanti;
  - libreria di traiettorie per orbita e focus (cerchio, spirale, rosa, Lissajous, random walk, Hénon, Rössler) + parametro continuo "periodico ↔ caotico";
  - trasformazioni della traiettoria (rotazione, scala, feedback, bit reduction, freeze);
  - accumulo picchi → parziali a istogramma (indipendente dall'ordine);
  - parametro "larghezza del centroide" (rumoroso ↔ intonato) legato alla rugosità;
  - clamp invece di wrap agli estremi dello spettro;
  - fallback per celle piatte senza picchi (sola wavetable dall'orbita);
  - modalità sidechain spettrale: FFT del sidechain → bin distribuiti sulle celle in base all'altezza.

### Decisioni sui punti James (11:52)
- **[D]** Traiettorie usate **per l'editing**: il gesto segue una traiettoria (cerchio, spirale, rosa, Lissajous, Hénon…) ed è applicato alle celle come **un unico evento atomico**.
- **[D]** Le trasformazioni del gesto (rotazione, scala, feedback, bit reduction, freeze) servono.
- **[D]** Terreno come inviluppo spettrale (Model B) confermato: valida la mappatura radiale.
- **[D]** Picchi → parziali per accumulo a istogramma.
- **[D]** Larghezza del centroide (rumoroso ↔ intonato) legata alla rugosità.
- **[D]** Niente suoni esterni: **solo sintesi**. Sidechain rinviato, 0 ingressi.
- **[D]** Normalizzazione sempre attiva: guadagno ∝ 1/√(celle attive).
- **[D]** **Link tra celle** con slope 0…1: 1 = interpolazione continua da centro a centro, 0 = gradini percepibili.
- **[D]** Anti-aliasing alla fonte: taglio a 20 kHz (parziali e wavetable band-limited), nessun wrap.
- **[D]** **Modello "planetario"**: nessuna traiettoria spaziale; ogni cella proietta dalla propria direzione fissa. **Cella 0 = focus = frontale**; ruotando la sfera si sposta ciò che sta davanti. L'ex focus libero (az/el) è sostituito dalla rotazione.
- **[✓]** SPEC aggiornata (§3.1, §5, §7, §8, §9, §12, §13, §14).

### Chiarimenti (11:59)
- **[D]** Le celle **non si muovono mai**; nessuna traiettoria per cella. Il movimento percepito nasce dall'evoluzione del terreno (erosione/tettonica) su più celle: **timbro = movimento**.
- **[D]** La lettura ad anello interna alla cella resta (era già decisa).
- **[D]** La cella 0 è sempre la cella 0 e punta sempre al frontale; la griglia è solidale con l'ascoltatore e si ruota il terreno. Esagono centrato sul frontale.
- **[D]** **Planetario**: l'ascoltatore è dentro il pianeta e le celle proiettano verso l'interno. Il rilievo verso l'esterno è solo una rappresentazione di comodo.
- **[D]** **Slope** = strumento morfologico sui confini delle celle selezionate, in [0, 1]: 0 = canyon (gradino + silenzio), 1 = interpolazione centro-centro di tutti i parametri morfologici.
- **[D]** Cella piatta = canyon = silenzio.
- **[!]** Nuova criticità: vista da fuori, la sfera è specchiata rispetto all'ascoltatore → serve una vista interna o etichette L/R riferite all'ascoltatore.
- **[✓]** SPEC aggiornata (§1, §5, §7, §9.1, §10, §14).

### Orientamento e viste UI (13:21)
- **[D]** Riferimento = ascoltatore, convenzione AmbiX (x davanti, y sinistra, z alto; azimuth positivo a sinistra).
- **[D]** Il lato destro della sfera proietta dalla destra (cella a az −90° → si sente a destra); l'audio non viene mai specchiato.
- **[D]** Due viste con un tasto per passare dall'una all'altra: **interna** (default, camera al centro verso la cella 0) ed **esterna** (orbitale, etichette F/B/L/R/U/D riferite all'ascoltatore + icona testa).
- **[✓]** SPEC §10.1 aggiunta.

### Fase 1 — scheletro DPF (13:23)
- **[✓]** Codice scritto in `plugins/GeoSynth/`: `Grid.h` (Goldberg 92, cella 0 esagono frontale, adiacenza), `Ambi.h` (SH ACN/SN3D ordine 7), `Noise.h` (Perlin seed deterministico), `Terrain.h` (fBm/ridged, 20480 campioni Fibonacci, descrittori volume + tilt), `Engine.h` (worker + triple buffer, 92 voci additive, encoding 64×92), `PluginGeoSynth.cpp`, `DistrhoPluginInfo.h`, `Makefile`.
- **[✓]** Test del nucleo in `tools/test_core.cpp` (griglia, adiacenza 12×5 + 80×6, convenzioni SH, SN3D, riproducibilità).
- **[D]** Scelte di fase 1 (provvisorie):
  - niente UI;
  - MIDI solo sul canale 1, monofonico (ultima nota); modalità Pianeta, oppure Solo cella per i test;
  - parametro **Sea Level** = soglia del canyon (sotto il livello → altezza 0 → silenzio);
  - voce = additiva fino a 32 armoniche con ricorrenza di Chebyshev, energia normalizzata (Σa² = 1); tilt a_n = n^−α, con α tra 2,5 (piatto, scuro) e 0,5 (ripido, brillante);
  - decorrelazione provvisoria: detune deterministico per cella (± cents) + fase iniziale casuale con seed fisso;
  - Drone (f0 fissa, gate sempre aperto) per testare senza MIDI;
  - normalizzazione 1/√(celle attive) calcolata nel worker;
  - anti-aliasing: nessuna armonica sopra min(20 kHz, 0,45·fs).
- **[!]** Wavetable ad anello, picchi → parziali e rugosità sono rimandati alla fase 2.

### Fase 1 — test e build (13:30)
- **[✓]** Test del nucleo: tutti OK. Griglia a 92 celle, cella 0 = (1,0,0) esagono, adiacenza 12×5 + 80×6, convenzioni SH AmbiX corrette, SN3D corretto, terreno in 10,3 ms, riproducibile.
- **[✓]** Build macOS VST3 + CLAP riuscita. Gli avvisi `pkg-config: command not found` sono innocui (nessuna UI in fase 1).
- **[!]** Con Sea Level 0,35 tutte le 92 celle risultano attive: la media sulla cella raramente vale 0, quindi i canyon sono rari. Da rivedere (es. usare la frazione di cella sopra il mare, oppure la mediana).

### Altezze effettive (13:33)
- **[D]** Altezze normalizzate in 0..1 su tutta la sfera; per ogni cella si usano **picco** (max) e **valle** (min) effettivi, non la media.
- **[D]** Volume = altezza del picco sopra il livello zero (Sea Level). Se il picco è sotto il livello, la cella è un canyon e tace. Con Sea Level = 0 si usa l'intero range 0..1.
- **[✓]** `Terrain.h` aggiornato: `CellData` espone `peak[]` e `valley[]`. Test esteso con le celle attive a Sea Level 0 / 0,5 / 0,8.
- **[P]** Mappatura della valle (e del dislivello picco − valle) ancora da decidere.

### Test picchi (13:35)
- **[✓]** Test e build OK.
- **[!]** I picchi per cella vanno da 0,629 a 1,0: ogni cella contiene almeno un punto alto. Celle attive: 92 a Sea Level 0 e 0,5, 89 a 0,8. Causa: alla frequenza base 1,5, con 5 ottave, il rilievo ha feature più piccole di una cella (~24°), e il massimo su ~220 campioni coglie sempre una cima.
- **[P]** Soluzioni proposte: (A) parametro **Scale** per la dimensione di continenti e catene; (B) separazione già prevista dalla spec: volume dal rilievo macro (≈ l ≤ 7), dettaglio fine solo per il timbro; (C) picco come percentile invece che come massimo.

### Modello "Civilization" (13:39)
- **[D]** Scelte le soluzioni A + B per i picchi.
- **[D]** Ispirazione: Civilization / Age of Wonders. Ogni esagono ha un **tipo di terreno**; celle adiacenti dello stesso tipo formano una **regione**; tra tipi diversi le celle sfumano con transizioni caratteristiche (montagna + montagna = catena, montagna + mare = scogliera).
- **[✓]** `Terrain.h` riscritto: rilievo macro (2 ottave) per picco/valle/tipo/regione, dettaglio micro per la rugosità, parametro **Scale**, 5 tipi (Canyon, Pianura, Collina, Montagna, Vetta), regioni con flood fill sul grafo delle celle.
- **[✓]** `Params.h` (+Scale), `Engine.h`, test esteso (tabella Scale × Sea con celle attive, regioni, conteggio dei tipi; coerenza delle regioni).
- **[✓]** SPEC §4.1 aggiunta (tipi, regioni, tabella delle transizioni proposte).
- **[P]** Da definire: il suono di ogni tipo e la tabella delle transizioni.

### Tabella Scale × Sea (13:46)
- **[✓]** Test e build OK; regioni coerenti.
- **[!]** Le celle alte dominano: con Scale 0,5–1 da 67 a 86 celle su 92 sono Vette (il massimo della cella pesca sempre il punto più alto). Con **Scale 2, Sea 0,35**: 14 Canyon, 8 Pianure, 7 Colline, 35 Montagne, 28 Vette, 15 regioni → equilibrio migliore, ma ancora sbilanciato verso l'alto.
- **[P]** Default Scale 2, Sea 0,35; soglie dei tipi rese regolabili (ora 0 / 0,25 / 0,5 / 0,8).

### Suono dei terreni — idea dell'utente (13:46)
- **[D]** Pianure = rumori di vario tipo, filtrati e tiltati ("vento sugli altipiani").
- **[D]** Salendo di quota: armoniche/inarmoniche sempre più chiare.
- **[D]** La frastagliatura delle pendenze (rugosità) → formanti / transienti.
- **[P]** Modello unificato proposto: per ogni parziale un risonatore eccitato da rumore, con banda B(h) che si stringe con l'altezza (h ≈ 0 → bande larghe sovrapposte = vento; h → 1 → quasi sinusoidi). Altezza continua → continuum rumore ↔ tono senza gradini; il tipo resta per regioni e transizioni.
- **[P]** Mappatura completa: picco h → volume + chiarezza; pendenza → tilt; posizione radiale dei picchi → frequenze; curvatura delle vette → affinamento del Q; rugosità micro → densità dei transienti (Poisson) + formanti; valle → fondo di rumore; dislivello → profondità dei formanti.
- **[!]** Il vento ha bisogno di movimento, ma un terreno statico dà un rumore statico.

### Risonatori + vento + range per tipo (13:49)
- **[D]** Modello a risonatori confermato.
- **[D]** Vento: opzione **c**, cioè modulazione lenta per cella + evoluzione del terreno.
- **[D]** Range **min/max per tipo di terreno**, come parametri. Regole documentate in SPEC §4.1: nelle sovrapposizioni vince il tipo più alto, nei buchi vale il range più vicino, il silenzio è solo Canyon.
- **[✓]** `Params.h`: + 8 range, Clarity Curve, Wind, Wind Rate; Scale di default = 2.
- **[✓]** `Terrain.h`: classificazione per range, rugosità normalizzata.
- **[✓]** `Engine.h`: voce riscritta come banco di risonatori su rumore (TDF-II in double, banda ∝ (1−h)^γ, guadagno normalizzato sulla banda, numero adattivo di risonatori), raffiche per cella. La sintesi additiva di Chebyshev è sostituita.
- **[✓]** Test: + benchmark del motore (CPU, RMS, stabilità).
- **[✓]** SPEC §4.1 e §5.0 aggiornate.
- **[!]** CPU da verificare con il benchmark.

### Benchmark (13:55)
- **[✓]** Tutti i test OK, build OK.
- **[✓]** Motore: **10,5 % di un core** (92 celle, drone, 48 kHz). Uscita stabile: W rms 0,29, picco 1,07. Margine sufficiente per transienti, formanti e polifonia.
- **[✓]** Default (Scale 2, Sea 0,35): 78 celle attive su 92, picchi tra 0,079 e 1.

### Primo ascolto (14:04)
- **[!]** Sea Level funziona al contrario: 0 = risonanze, 1 = rumore. Causa: h = (picco − Sea)/(1 − Sea), quindi alzando il mare tutte le altezze si abbassano e le bande si allargano.
- **[!]** "Non si sente molto ambisonico": tutto è estremamente largo, sia il rumore sia la parte armonica.
  - Cause probabili: (1) tutte le celle suonano insieme con livelli simili → campo diffuso; (2) tutte le celle hanno la stessa serie armonica di f0 → si fondono in un'unica sorgente larghissima; (3) le modalità di selezione MIDI (Single/Cluster) e le frequenze dai picchi, che darebbero identità e posizione, non ci sono ancora.
- **[✓]** Correzione Sea Level: altezza **assoluta** per tipo e chiarezza; il mare decide solo il silenzio (con dissolvenza costiera di 0,05).
- **[✓]** Nuovo parametro **Height Contrast**: volume = picco^contrasto (default 2), per aumentare il contrasto tra le direzioni.
- **[✓]** SPEC §4.1 aggiornata.

### Livello del vento (14:13)
- **[D]** Il rumore è troppo alto. Vento di base a **0,05**, fino a **0,3** durante le folate.
- **[✓]** Nuovi parametri Wind Level (0,05) e Wind Gust Max (0,3); Wind diventa **Wind Gustiness**. Si attenua solo la quota ventosa della cella, (1 − h)^γ; le parti tonali restano invariate. Folate = parte positiva di un rumore lento, più forti sulle celle rugose.
- **[P]** Tornado: eventi rari, forti e ampi (non essenziale ora).
- **[✓]** SPEC §5.0 aggiornata.

### Ascolto 2 (14:19)
- **[✓]** Meglio. Le sorgenti sono ancora più diffuse del desiderato, ma accettabili per ora.
- **[D] Obiettivo futuro:** direzionalità molto più alta. Leve da valutare:
  - identità spettrale per cella (frequenze dai picchi): spettri diversi non si fondono;
  - transienti / onset dalla rugosità: gli attacchi si localizzano meglio dei suoni stazionari;
  - modalità di selezione MIDI (Single / Cluster): meno celle simultanee;
  - meno energia diffusa (vento basso, contrasto alto);
  - verificare la catena di decodifica (ordine 7, nessun max-rE che allarghi il lobo, Solo Cell come riferimento).
- **[D] UI:** confini tra i tipi **linkati** (max Pianura = min Collina, max Collina = min Montagna…) su **un'unica riga**.
- **[✓]** Anticipato nel DSP: gli 8 parametri min/max sostituiti da 3 confini (Plain|Hill, Hill|Mountain, Mountain|Summit), ordinati per costruzione. Le regole su sovrapposizioni e buchi non servono più. SPEC §4.1 aggiornata.

### Picchi come parziali (14:22)
- **[D]** Priorità: picchi → parziali, per dare identità spettrale a ogni cella.
- **[✓]** `Terrain.h`: intorni dei campioni precalcolati (raggio 4°), rilevamento dei massimi locali con prominenza locale, mappatura radiale armonica (istogramma) e inarmonica (2^(ottave·dN) + detune angolare), centro geometrico ↔ baricentro, riserva armonica per le celle senza picchi. `CellData` + ratio/nPart/nPeaks.
- **[✓]** `Engine.h`: risonatori sui rapporti dai picchi.
- **[✓]** `Params.h`: + Inharmonic, Peak Octaves, Peak Threshold, Peak Centre.
- **[✓]** Test: statistiche dei picchi e verifica dei rapporti. Scrive `tools/cells_harmonic.csv` e `tools/cells_inharmonic.csv` (mappa di tutte le celle: direzione, tipo, picco, regione, picchi, rapporti) per identificarle.
- **[✓]** SPEC §6.0 aggiunta.

### Identificazione delle celle (14:25) — seed 1, Scale 2, Sea 0,35, armonica
- **[✓]** Test OK, motore al 7,9 % di un core. Picchi per cella: media 2,4 (max 9), parziali per cella in media 5,1.
- **Mappa** (az + = sinistra):
  - **Continente di Vette** (regione 0, 43 celle): avanti, da circa −70° a +110° di az, sopra e sotto l'orizzonte; prosegue dietro (az ±130–180°, el 0…+60°).
  - **Catena montuosa** (regione 2, 12 celle): a destra in alto (az −15…−130°, el +6…+67°).
  - **Montagne** (regione 1, 13 celle): in basso e dietro (el −5…−65°).
  - **Mare/Canyon** (regione 4, 14 celle): a sinistra e in basso (az +15…+175°, el negativa), silenzio.
  - **Costa di colline** (regione 8, 4 celle): a sinistra dietro (az 138–165°).
- Celle tipiche per l'ascolto: 0 (frontale, Vetta, armoniche 7 e 11), 33 (catena, 8 parziali), 35 (Vetta sinistra-alto, 5 parziali), 27 (catena, 3-6-9-11-13).
- **[!]** Nessuna Pianura a Sea 0,35: i confini erano su altezza assoluta, quindi la fascia 0–0,25 stava sotto il mare. **Corretto:** i tipi ora si misurano sopra il mare.
- **[!]** 17 celle senza picchi usavano la serie armonica completa, anche se erano Vette (es. cella 2): suonavano dense e brillanti. **Corretto:** se non c'è un massimo interno, vale il punto più alto della cella; la riserva armonica resta solo per le celle piatte (dislivello < 0,05).
- **[!] Osservazione:** quasi tutte le parziali sono armoniche alte (6–15): identità forte, ma fondamentale spesso assente (pitch ambiguo). **[P]** Opzione "includi fondamentale".
- **[✓]** SPEC §6.0 aggiornata.

### Ascolto 3 — direzionalità (14:35)
- **[✓]** Direzionalità migliorata. Scorrendo Solo Cell, le celle si collocano in punti diversi dello spazio. La catena ambisonica (encoding + decoder) funziona: la larghezza precedente dipendeva dal sound design.
- **[!]** Ascolto fatto con cuffie con cavo difettoso: va ripetuto con un ascolto affidabile.
- **[R]** Alcune celle sembrano più vicine, altre più lontane. Ipotesi: dipende da livello (picco^contrasto) e brillantezza (le armoniche alte sembrano vicine, il rumore cupo lontano). Potrebbe diventare una scelta voluta: quota = vicinanza.

### Fondamentale + modalità MIDI (14:38)
- **[D] Principio del pianoforte** (utente): più celle insieme formano uno strumento unico (un pianoforte lontano); dall'interno si sente la direzionalità delle singole corde. Continenti/regioni = macro-timbri larghi; montagne isolate = sorgenti puntiformi. Riportato in SPEC §1.
  - **[P]** Conseguenza da implementare: **Region Fusion**, cioè le celle di una regione condividono in parte lo spettro della regione (che si fonde in un macro-timbro), mentre le celle isolate (regione piccola, alta prominenza) tengono uno spettro proprio (sorgente puntiforme).
- **[✓]** Parametro **Fundamental** (0..1).
- **[✓]** Modalità sul **canale 2**: Single, Cluster, Random, Ridge, Isoline, Region, Band, Hemisphere, Planet. Keymap nota % 12, Mode Hold (latch/hold), parametri per ciascuna modalità, snapshot al note-on del canale 1, normalizzazione sulle celle selezionate. Bacino rimandato (al suo posto Region).
- **[✓]** Corretto in revisione: `rebuildSelection` riceve i `CellData` dal chiamante, perché una seconda `read()` del triple buffer durante `render()` avrebbe potuto scambiare il buffer in uso.
- **[✓]** Test: conteggio delle celle per modalità. SPEC §6.0 e §7.0 aggiornate.

- **[✓]** (14:45) Verificato dall'utente: funziona.

### Motore evolutivo — progetto (14:45)
- **[P]** Alternativa chiave:
  - (A) **evoluzione procedurale in forma chiusa**: il terreno è una funzione del tempo evolutivo τ (deriva = noise che si sposta, tettonica = placche che ruotano attorno ai poli di Eulero con sollevamento sui fronti convergenti, erosione = attenuazione delle ottave alte ∝ exp(−k·τ·f²), cioè diffusione). Riproducibile per costruzione, seek istantaneo, niente checkpoint.
  - (B) **simulazione iterativa** sulla heightmap (erosione termica/idraulica vera): più realistica (valli scavate, depositi), ma dipende dal percorso → servono checkpoint per il seek e Bake.
- **[P]** Orologio τ: Live (libero) / Project (τ = secondi del transport × velocità) / Manual (τ = parametro Time automatizzabile).
- **[P]** Transizioni morbide: glide sui rapporti e sulle ampiezze delle parziali; aggiornamenti del terreno a ~10 Hz.

### Motore evolutivo — implementazione (A) (14:50)
- **[D]** Scelta: **A ora, B dopo**. Orologio: **tutti e tre** (Live / Project / Manual).
- **[✓]** `Terrain.h`: deriva per ottava, tettonica procedurale (placche Voronoi rotanti, trasporto con fusione morbida al confine, sollevamento sui fronti convergenti / rift su quelli divergenti, crescita con lo spostamento), erosione come diffusione delle ottave alte. Pendenza dai vicini: il calcolo costa meno di prima.
- **[✓]** `Engine.h`: orologio τ (`updateClock`), ricalcolo nel worker a Evo Update Hz quando τ cambia, glide di rapporti e ampiezze delle parziali.
- **[✓]** `Params.h`: + Evo Clock (enum Live/Project/Manual), Evo Speed (0 = congelato, default), Evo Time, Evo Update, Drift, Tectonics, Plates, Erosion.
- **[✓]** Plugin: `DISTRHO_PLUGIN_WANT_TIMEPOS`, transport → orologio.
- **[✓]** Test: differenze del terreno a τ 0 / 30 / 120 s, riproducibilità a parità di τ, costo del calcolo, benchmark con evoluzione veloce (stabilità del glide).
- **[✓]** SPEC §3.4 aggiunta.
- **[!]** In Project, automatizzare Evo Speed fa saltare τ: per il controllo fine si usa Manual + Evo Time.

### Ascolto evoluzione (15:01)
- **[!]** Funziona ma è "scattoso": picchi e smussamenti nascono quasi istantaneamente.
- Cause individuate:
  1. glide troppo corti (30–80 ms);
  2. un picco che supera la soglia entra subito con l'ampiezza della soglia, e la normalizzazione dell'energia lo porta comunque a piena energia;
  3. negli slot ordinati per frequenza, l'arrivo di un picco sposta tutti gli slot → salti e glissandi spuri;
  4. volume e altezza della cella cambiano a gradini (aggiornamenti a 10 Hz);
  5. velocità di base troppo alte.
- **[✓]** Correzioni:
  1. **Morph Time** (default 1,5 s) per ampiezze, volume e altezza; i rapporti scivolano in metà tempo;
  2. nascita morbida (smoothstep sulla prominenza) + pavimento di energia;
  3. **slot fissi = numero d'armonica** in modalità armonica;
  4. glide anche su volume e altezza della cella;
  5. velocità ridotte di circa 3× (placche 0,02 → 0,006, deriva 0,05 → 0,015, erosione 0,01 → 0,003).
- **[✓]** SPEC §3.4 aggiornata.

### Vento geografico + inarmonica più espressiva (15:19)
- **[✓]** Evoluzione: "molto meglio, ottimo".
- **[!]** Le pianure hanno un rumore bianco costante e diffuso. Voluto: il tipo di rumore deve cambiare con filtri/tilt nelle varie pianure, o con la distanza.
  - Cause: le celle piatte usavano la serie armonica di f0 (il vento seguiva il pitch) e una quota di vento parziale (non tutto il livello del vento).
- **[!]** In modalità inarmonica non si sentono grandi cambi di centroide né battimenti marcati.
  - Cause: tilt troppo ripido (r^−2,5 spegneva le parziali alte), detune angolare di soli ±5 cent e picchi equidistanti rari.
- **[✓]** Pianure = banco del vento in Hz assoluti, colorato dalla geografia: mare vicino → fruscio alto; entroterra → rombo basso; montagne vicine → fischio stretto; rugosità → più brillante; jitter per cella. Distanze da mare e montagne con BFS sul grafo delle celle. Slot riservati 27..31 per il vento.
- **[✓]** Tilt più dolce (α max 1,5).
- **[✓]** Battimenti: gemello detunato per ogni picco (Beating, Beat Detune ∝ rugosità).
- **[✓]** SPEC §6.0 aggiornata.

### Test (16:02)
- **[✓]** Test OK. Battimenti presenti (cella 0 inarmonica: 2,18/2,19 e 3,77/3,78). Motore al 6,3 %.
- **[!]** "Celle senza picchi 0": nessuna cella è abbastanza piatta, quindi il banco del vento non si attivava mai. **Corretto:** il vento si attiva per **tipo Pianura** (oltre che per le celle piatte).
- **[!]** `make: Nothing to be done`: il plugin non è stato ricompilato. Serve forzare la build (touch o clean).
- **[R]** W rms del benchmark sceso da 0,23 a 0,044: fade-in del Morph Time (1,5 s su 2 s di test) + pavimento di energia. Da verificare all'ascolto se il livello generale va alzato.

### Riflessione sul motore (16:11)
- **[✓]** Ascolto: "meglio"; il resto funziona.
- **[R]** Osservazione dell'utente: il suono ricorda un synth vecchia scuola; dubbio sull'efficienza.
- **[R]** Valutazione:
  - **efficienza**: il banco di risonatori costa circa il 6–10 % di un core; il costo è dominato dai filtri, non dall'eccitazione. Passare a impulsi **non fa risparmiare CPU**.
  - **picchi → impulsi** (altezza = energia) che eccitano risonatori a forma di montagna: utile per il **carattere** (attacchi pizzicati/percossi) e per la **localizzazione** (gli onset si localizzano meglio dei suoni stazionari → obiettivo direzionalità).
  - **forme d'onda scelte dalla frastagliatura** (sine/saw/square…): suonerebbe *più* vecchia scuola, non meno. Meglio far diventare forma d'onda il **terreno stesso**: la **lettura ad anello** attorno al picco, prevista dall'inizio ma non ancora implementata. Una pendenza frastagliata dà da sola una forma d'onda ricca. È anche molto efficiente (una lettura di tabella per cella e per campione, con mip-map band-limited calcolate nel worker).
- **[P]** Architettura ibrida per cella (sorgente–filtro):
  1. **corpo** = wavetable ad anello (la forma della montagna), intonata su f0;
  2. **filtro** = i risonatori dei picchi, eccitati dalla wavetable invece che dal rumore → la montagna "canta" attraverso la propria geometria (formanti);
  3. **transienti** = impulsi nei risonatori: alla nascita dei picchi (evoluzione), al note-on, alle folate sulle celle rugose.
  - Le pianure restano a rumore (vento).

### Sorgente–filtro + eccitatore (16:14)
- **[D]** Architettura ibrida approvata.
- **[D]** Idea dell'utente: selettore dell'eccitatore **Continuous / Pulse / Random**. In Random ogni gruppo di celle è continuo o impulsivo con una probabilità. Implementato **per regione**, coerente con il principio del pianoforte: una regione è un unico strumento.
- **[!]** Chiarito: la lettura ad anello non era ancora implementata (era prevista dalla spec).
- **[✓]** `Terrain.h`: wavetable ad anello (128 punti, DFT, 6 livelli di mip-map, RMS 0,707), assegnazione dell'eccitatore per regione (ancora = cella di indice minimo, deterministica dal seed).
- **[✓]** `Engine.h`: wavetable → risonatori (tono) + Breath (rumore) + Body (diretto); impulsi Poisson / nascita picco / note-on; ingressi calibrati separatamente (rumore, tono, impulso).
- **[✓]** `Params.h`: + Ring Radius, Body, Breath, Exciter (enum), Pulse Probability, Pulse Rate, Strike.
- **[✓]** Test: wavetable finite con RMS 0,707, Random coerente per regione, benchmark in modalità Random.
- **[✓]** SPEC §5.1 aggiunta.

### Ascolto sorgente–filtro (16:24)
- **[✓]** Piace. Ring Radius cambia molto il timbro (va bene).
- **[!]** In Drone + Pulse non si sente pulsare (accettato per ora). Causa probabile: con ~40 celle impulsive a ~2 impulsi/s ciascuna e risonanze lunghe sulle vette (decadimento ~1/(π·B), fino a secondi), gli impulsi si sovrappongono in una tessitura continua; sulle celle basse i tonfi brevi sono coperti dal vento.
  - **[P]** Parametro **Pulse Decay** (accorcia le risonanze delle celle impulsive) per impulsi distinti; per ascoltarli ora: Solo Cell / Single e Pulse Rate basso.
- **[R]** Breath si perde un po' nel rumore di fondo del vento: accettabile.

### Correzione Pulse (16:26)
- **[!]** Correzione dell'utente: in Pulse le celle **non suonano affatto** (nessun attacco, corpo o presenza), non si tratta di impulsi coperti. La mia spiegazione precedente era sbagliata.
- **[R]** Causa reale: le celle impulsive usavano la banda della chiarezza. Per la maggior parte delle celle Q ≈ 2–20 (bwRel = 0,002 + (1 − h)^γ: per h = 0,9 vale ~0,1), quindi l'impulso decadeva in pochi millisecondi con energia quasi nulla (circa −34 dB di picco, durata ~ms). In più l'impulso era dimezzato.
- **[✓]** Le celle impulsive hanno banda dal **Pulse Decay** (B = 1/(π·T), default 0,5 s); impulso a piena ampiezza; Breath ridotto a 1/4 nelle celle impulsive.
- **[✓]** Test: confronto dell'RMS tra Continuous e Pulse (solo celle tonali); Pulse deve stare entro 20 dB.

- **[✓]** (16:33) Test OK: W rms Continuous 0,135, Pulse 0,144 (+0,5 dB) → le celle impulsive ora suonano con energia comparabile. Motore al 7,3 % di un core. Build OK.

### Pulse "gratta" (16:36)
- **[!]** Pulse ora c'è ma è troppo breve. Sopra qualche decimo di Hz gli impulsi diventano un "gratto" elettrico (come un clip senza fade) e perdono la coda.
- **[R]** Cause:
  - l'eccitazione era un impulso di un solo campione, cioè un click a banda piena: tutte le bande fino a 20 kHz rispondono con un fronte ripido;
  - a rate alto i colpi si sommano senza compensazione, quindi i picchi crescono (possibile clip nel decoder) e le code vengono mascherate.
- **[✓]** Martelletto: impulso a finestra di Hann lungo **Pulse Hardness** ms (default 5), a somma unitaria. Compensazione 1/√(rate·decadimento).

- **[!]** (16:38) Test FALLITO: Pulse −22,7 dB rispetto a Continuous. Causa: la finestra di Hann da 5 ms è un passa-basso con taglio a circa 400 Hz, mentre le parziali (armoniche 6–15 di 110 Hz, cioè 0,7–1,7 kHz) stanno sopra, quindi erano quasi spente.
- **[✓]** Compensazione del passa-basso per parziale (fino a +12 dB) e Pulse Hardness di default a 1 ms. Il test resta come guardia.

### Pulse ancora muto in Reaper (16:49)
- **[✓]** Il "gratto" è sparito.
- **[!]** Pulse non emette suoni: ogni tanto solo una "scintilla" di rumore bianco, nessun colpo.
- **[R]** Ipotesi principale: **ordine dei parametri cambiato**. Ho inserito parametri nuovi in mezzo alla lista, ma DPF usa l'indice come ID del parametro e Reaper ripristina i valori salvati per indice, quindi nell'istanza esistente i valori finiscono su parametri sbagliati. Per esempio un Pulse Decay di 0,02 s darebbe solo brevi ping simili a scintille. Il test offline invece (valori di default) dava Pulse ≈ Continuous.
- ~~Regola: parametri nuovi solo in fondo~~ → **[D] revocata dall'utente**: i parametri si inseriscono dove ha senso logicamente; la suddivisione si farà con la GUI. L'ordine si congela prima della release.
- **[✓]** Il test ora scrive `tools/pulse_W.wav` e `tools/continuous_W.wav` (canale W, 4 s, normalizzati) per verificare il segnale fuori dal DAW.

### Causa trovata dall'utente (16:54)
- **[!]** Pulse ha un attacco lungo, "quasi uno strumento a fiato", e non decade: l'energia continua a entrare. Visibile anche nel WAV generato.
- **[R]** Causa: il rumore Breath (×0,25) restava nelle celle impulsive. In risonatori con B ≈ 0,6 Hz (Pulse Decay 0,5 s) il rumore diventa un tono sostenuto, con un inviluppo che sale in ~1/B ≈ 1,5 s. La normalizzazione di BN rende quel rumore filtrato forte quanto il tono, quindi il colpo spariva sotto un suono continuo. Il mio test (RMS Pulse ≈ Continuous) misurava proprio questo sostenuto: test sbagliato.
- **[✓]** Celle impulsive senza eccitazione continua (Breath = 0). Ora un impulso ha attacco e decadimento rapidi, e la coda è solo la risonanza propria.
- **[✓]** Test corretto: confronta l'**escursione dell'inviluppo** (finestre di 50 ms). Pulse deve superare Continuous di almeno 6 dB (colpi e decadimenti, non sostenuto) e restare entro 40 dB di RMS.

### Pulse ancora sostenuto (16:56)
- **[!]** Stesso problema con il test nuovo: suono sostenuto, attacco lento. Escursione dell'inviluppo: Pulse 6,6 dB contro Continuous 11,2 dB (test FAIL).
- **[R]** Causa (una volta tolto Breath, l'unica energia rimasta sono i colpi): **densità**. Ogni cella aveva colpi indipendenti a Pulse Rate × (0,3 + 0,7·rugosità) × (1 + 3·folata), cioè fino a 8 Hz, su circa 80 celle, con code di 0,5 s. Centinaia di colpi casuali al secondo, sovrapposti, si sommano in una nuvola stazionaria. L'"attacco lento" è l'accumulo delle code all'inizio. Un colpo singolo ha attacco di 1 ms.
- **[✓]** Colpi **per regione**: un evento di Poisson per regione colpisce insieme tutte le sue celle impulsive (coerente con il principio del pianoforte). Pulse Rate di default 0,5 Hz, cioè ~15 regioni × 0,5 Hz ≈ 7 colpi/s sul pianeta intero.
- **[✓]** Test sull'inviluppo fatto su **una sola cella** (Solo 0, Pulse Rate 2 Hz): Pulse deve superare Continuous di almeno 15 dB.

- **[✓]** Verificato dall'utente: Pulse ora funziona.

---

## 2026-11-26

### Stato del progetto
**Fatto:**
- griglia di 92 celle, cella 0 frontale; encoding ACN/SN3D di 7° ordine; VST3 + CLAP (macOS);
- terreno macro/micro, Scale, Sea Level, Height Contrast; 5 tipi, regioni, confini linkati;
- picchi → parziali (armonica a slot fissi, inarmonica + battimenti, fondamentale);
- sorgente–filtro: wavetable ad anello → risonatori, Body, Breath;
- eccitatore Continuous / Pulse / Random per regione, con martelletto e colpi per regione;
- vento geografico delle pianure (mare / entroterra / montagne), folate;
- modalità MIDI sul canale 2 (9 modalità), canale 1 monofonico;
- evoluzione in forma chiusa (deriva, tettonica, erosione), orologio Live / Project / Manual, Morph Time;
- test automatici + WAV di verifica.

**Manca:**
1. **Region Fusion** (principio del pianoforte).
2. **GUI**: sfera con viste interna/esterna, zoom cella, slider dei confini, organizzazione dei ~60 parametri.
3. **Editing del terreno**: pennelli, editing per cella, gesti a traiettoria (evento atomico), strumento Slope (canyon ↔ interpolazione), salvataggio delle modifiche nello stato del plugin.
4. **Polifonia** sul canale 1; onset ritardato per anello nel Cluster; modalità **Bacino**; keymap editabile.
5. **Accordature**: Scala (.scl/.kbm) + MTS-ESP.
6. **Erosione simulata (B)** con checkpoint e Bake.
7. **Tornado**.
8. **Build Windows/Linux** (`build_cross.sh`).
9. Congelare l'ordine dei parametri prima della release.
10. Tesi: test d'ascolto (direzionalità, larghezza), verifica dei DOI mancanti, lettura completa della tesi di James.

- **[D]** (14:03) Ordine accettato: Region Fusion → GUI + editing → polifonia → accordature → build cross → erosione B.

### Region Fusion (14:03)
- **[✓]** `Terrain.h`: `regionFusion()`. Peso f = Fusion × (1 − 1/dimensione): miscela armonica per slot, lista comune per l'inarmonica, wavetable miscelata con la media della regione; energia della cella conservata; celle isolate invariate.
- **[✓]** `Engine.h`: fase iniziale della wavetable casuale per cella (decorrelazione delle celle fuse).
- **[✓]** `Params.h`: + Region Fusion (default 0,6).
- **[✓]** Test: somiglianza spettrale tra vicine della stessa regione (Fusion 0 vs 1) e celle isolate invariate.
- **[✓]** SPEC §4.2.

### Ascolto Region Fusion (14:30)
- **[!]** Con Fusion = 1 il timbro è coeso, ma sembra un **mono-timbro largo** più che vari timbri con caratteristiche comuni (forse anche per le cuffie).
- **[R]** Era il comportamento della prima versione: miscelando le parziali, a Fusion = 1 le celle di una regione grande diventavano identiche (f = 1 − 1/n ≈ 1).
- **[✓]** Fusione dell'**inviluppo spettrale** invece delle parziali: ogni cella tiene i propri picchi, l'energia per banda di 1/2 ottava va verso la media della regione (formante comune); wavetable fusa al massimo al 50 %.
- **[✓]** Test: somiglianza dell'inviluppo tra vicine (Fusion 0 → 1), posizioni dei picchi invariate, celle isolate invariate. SPEC §4.2 aggiornata.

---

## 2026-11-30

### Region Fusion inudibile (08:04)
- **[!]** Nessun cambiamento udibile tra Region Fusion attiva e spenta.
- **[R]** Causa: la v2 fondeva solo l'inviluppo per bande di 1/2 ottava, scalando le parziali già presenti. Con 2–3 picchi per cella spesso c'è una sola banda occupata, e la normalizzazione all'energia originale annulla la correzione: effetto quasi nullo.
- **[✓]** v3: ogni cella **tiene le proprie parziali e aggiunge le 8 parziali comuni** della regione (energia proprie + f · comuni, normalizzata). A f = 1 metà propria, metà comune.
- **[✓]** Test: somiglianza (coseno) tra vicine della stessa regione deve crescere di almeno 0,15; parziali proprie conservate; isolate invariate. SPEC §4.2 riscritta.

### Riflessione: generazione procedurale "roguelike" (08:08)
- **[R]** Domanda dell'utente: strutturare il synth come le mappe roguelike? Celle fisse, comandi che modificano le **regole** di generazione, quindi un set di wavetable modificato in tempo reale.
- **[R]** Valutazione:
  - il synth è già procedurale (seed + regole → terreno → descrittori → parziali/wavetable, 92 celle fisse, ricalcolo nel worker);
  - la differenza reale è tra **campo continuo campionato** (oggi) e **tile discrete con regole di adiacenza** (roguelike: Wave Function Collapse, automi cellulari);
  - CPU audio: nessun guadagno (il costo è nei risonatori, circa 7 %); guadagno solo nel worker (92 celle invece di 20480 campioni) e nella **controllabilità**;
  - si perderebbero i picchi reali dentro la cella, la lettura ad anello e il morph continuo dell'evoluzione;
  - si guadagnerebbero regole leggibili e musicali (tabella delle transizioni montagna + mare = scogliera, probabilità dei tipi, lunghezza delle catene) e un editing naturale per tile.
- **[P]** Ibrido: uno **strato di regole a livello di cella** (WFC / automa cellulare con matrice di adiacenza = tabella delle transizioni di §4.1) che genera tipi e regioni e **guida** il campo continuo (bias di altezza per cella), che resta il substrato per picchi, anelli ed evoluzione.

### Ibrido roguelike + Region Fusion a template (08:11)
- **[D]** Ibrido approvato; l'utente pensa che possa aiutare Region Fusion.
- **[R]** Perché aiuta: la fusione per media (v1–v3) dipende da quanto le celle si somigliano già; con un **template di regione generato dalle regole** la regione diventa uno "strumento" con un'identità propria, stabile e caratteristica del tipo.
- **[✓]** `Terrain.h`: `applyRules()` (WFC morbido sul grafo, frequenze Land Mass / Relief, adiacenza Coherence / Chains / Cliffs, spinta del noise), bias morbido del campo continuo (Rule Strength), `regionTemplate()` (3–6 parziali comuni per tipo/seed/ancora), wavetable comune = cella più alta della regione.
- **[✓]** `Params.h`: + Rule Strength, Noise Influence, Land Mass, Relief, Coherence, Chains, Cliffs. `CellData.tile[]`.
- **[✓]** Test: tipo finale = tile in almeno 60/92 celle a Rule Strength 1; Coherence 0 → 1 riduce il numero di regioni.
- **[✓]** BIBLIOGRAFIA §J (Karth & Smith 2017/2021, Johnson et al. 2010 [DOI non verificato], Shaker et al. 2016). SPEC §4.3.
- **[!]** (08:17) Errore di compilazione: `P`, `cellOf`, `count`… "undeclared". Causa: nel sostituire il blocco della wavetable ho cercato la fine con la stringa `"    }\n"`, che è contenuta anche in `"        }\n"`, e ho lasciato una graffa in più che chiudeva la classe prima dei membri privati. **[✓]** Graffa rimossa, bilancio delle graffe verificato.
- [ ] Test + ascolto di Region Fusion (0 ↔ 1).
- [ ] GUI + editing.
- [ ] Region Fusion (principio del pianoforte).
- [ ] UI.
- [ ] Region Fusion (principio del pianoforte).
- [ ] UI.
- [ ] (B) Erosione simulata.
- [ ] Build Windows/Linux (`build_cross.sh`).
- [ ] Region Fusion (principio del pianoforte).
- [ ] (B) Erosione simulata come strato opzionale.
- [ ] Region Fusion (principio del pianoforte).
- [ ] Region Fusion (principio del pianoforte).
- [ ] Evoluzione del terreno (tettonica, erosione, deriva) + riproducibilità Project/Live.
- [ ] UI (sfera, viste interna/esterna, zoom cella, slider dei confini su una riga).
- [ ] Aggiungere GeoSynth a `build_cross.sh`.
- [ ] Diagnosi: Solo Cell localizza bene? (separa encoding/decoder da sound design)
- [ ] Identità spettrale per cella: frequenze dai picchi (mappatura radiale).
- [ ] Modalità MIDI di selezione (almeno Single e Cluster).
- [ ] Test in Reaper con un decoder binaurale (IEM), checklist in chat.
- [ ] Aggiungere GeoSynth a `build_cross.sh` (Windows/Linux).

### Dopo l'ibrido (08:25)
- **[✓]** All'energy visualizer sembra funzionare meglio.
- **[!]** Evoluzione ed erosione non sembrano funzionare; burst continui di rumore bianco; i parametri di generazione cambiano poco il suono.
- **[R]** Cause:
  1. il bias delle tile era applicato anche al campo completo: creava **picchi statici al centro delle celle** che dominavano picchi e timbro, quindi noise, evoluzione ed erosione si sentivano poco (punti 1 e 3);
  2. il WFC veniva ricalcolato a ogni passo dell'evoluzione con pesi dal noise in movimento: l'ordine di collasso cambiava e **molte tile cambiavano di colpo**, pianure comprese (punto 2);
  3. le regole creano più **pianure** di prima (prima quasi nessuna), e il vento era a banda molto larga (Q 0,8, fino a ~23 kHz) con folate ×6 → **raffiche che suonano come rumore bianco** (punto 2).
- **[✓]** Correzioni:
  1. bias **solo sul macro** (volume, tipo, regioni); picchi, timbro, anello e rugosità restano del noise;
  2. **tile in cache calcolate a τ = 0**, ricalcolate solo quando cambiano i parametri di generazione o di regola;
  3. vento più domato: centro fino a ~3,5 kHz, bande ±1,5 ottave, Q minimo 1,5.
- **[✓]** SPEC §4.3 aggiornata.

### Gerarchia dei controlli e Smoothness
- **[?]** Richiesta: controlli gerarchici (globali → locali → temporali → esecuzione), procedure dal globale al locale, ogni cambio con un tempo di smoothness, organico anche in pulse.
- **[✓]** Parametri riordinati e prefissati **G: / L: / T: / P:** (SPEC §0). L'ordine cambia: reinserire il plugin in Reaper.
- **[✓]** Morph Time → **T: Smoothness**: one-pole sui parametri continui, glide della wavetable, incrocio degli eccitatori (continuo/pulse/vento).
- **[✓]** Temporale: **automa cellulare delle tile** (SPEC §3.5): erosione/tettonica/mare spostano un tipo nel successivo, mediando l'altezza tra generazioni.
- **[ ]** Controllo fine per regione/cella → fase GUI + editing.

### Ascolto (08:49)
- **[!]** Rule Strength non trovato (è "G: Rule Strength"); le celle si accendono e spengono ma le regioni non si muovono; burst di rumore bianco ancora presenti.
- **[R]** L'automa convergeva subito (6/92 celle in 20 generazioni): erosione e sollevamento si fermano, la "memoria" riportava indietro.
- **[✓]** Automa v2: **deriva delle regioni** (copia dalla vicina a monte di una rotazione globale, p ∝ Drift), memoria rimossa, sollevamento spontaneo raro. SPEC §3.5.
- **[!]** I burst restano anche con tutti i parametri del rumore a 0.

### Diagnostica dei burst (09:05)
- **[✓]** tools/burst_probe.cpp: 6211 burst, **tutti in celle di vento (5363) o di mare (848)**, nessuno in celle tonali o pulse.
- **[R]** Causa: un unico guadagno per cella, wMix = (1−windSm) + windSm·Wind Level, con windSm che insegue il tipo in Smoothness. A ogni cambio pianura ↔ altro tipo (frequenti con l'automa e con le celle "piatte") l'eccitazione del banco del vento saliva subito, ma il guadagno scendeva a Wind Level solo dopo ~Smoothness. Risultato: rumore a pieno volume anche con Wind Level 0. In più windEx e pulseSm non si aggiornavano mentre la cella taceva: al risveglio partivano da valori vecchi (le celle "mare"). E all'avvio windSm partiva da 0, quindi tutte le pianure erano a pieno volume per circa 1,5 s. Il rilevatore aveva anche un falso allarme all'avvio (media iniziale −120 dB).
- **[✓]** Correzioni: percorsi vento e tonale con guadagni separati (banco del vento sempre × Wind Level); glide aggiornati anche a cella muta; stati inizializzati dal terreno al primo blocco; rilevatore corretto (media dal primo valore, analisi da t > 3 s, conteggio per secondo).
- **[✓]** Ricerca sul vento (BIBLIOGRAFIA §K: Taylor, raffica 1−cos, Hannesdóttir, Kaimal, Selfridge, Curle, Farnell) → proposta "vento a eventi" in SPEC §5.2.

### Verifica dei burst (30/11, 09:13)
- **[✓]** burst_probe: **0 burst** (tonali 0, pulse 0, vento 0, mare 0), 0 finestre W rumorose. La correzione di §5.0 è confermata offline.
- **[✓]** test_core: **tutti OK (0 errori)**. Motore al 7% di un core; automa delle tile: 20/92 celle cambiate tra τ 0 e 200, deterministico.

- **[!]** `make` va lanciato in `plugins/GeoSynth/` (il Makefile è lì).

### Ascolto (09:34)
- **[✓]** Molto meglio: niente più burst.
- **[!]** Ogni tanto il vento e alcune montagne fanno "scalini".
- **[R]** Tre dati del worker arrivavano al motore senza glide: `roughN` (profondità delle folate), `windQ` (salti di 5/6 con le montagne vicine), `hasWt` (wavetable accesa/spenta di colpo).
- **[✓]** Glide in Smoothness per tutti e tre; la wavetable sfuma congelata.

### Ascolto (09:41) → vento come secondo strumento
- **[!]** Il vento continua a scattare; poco soddisfacente. Richiesta: vento come "secondo strumento" in parallelo, con la stessa logica del terreno.
- **[R]** Il vento era un tipo di cella: a ogni passo dell'automa una cella passava pianura ↔ altro e il vento la seguiva. I glide ammorbidivano, ma la causa restava.
- **[✓]** Decisione (10:03): opzione A, **strato vento separato nello stesso plugin** (niente secondo VST per ora).
- **[✓]** `Wind.h`: campo continuo sulla sfera con fondo + raffiche a eventi (SPEC §5.2: Poisson, 1−cos, trasporto di Taylor zonale, fetch, u³, Strouhal). Il terreno lo modula solo lentamente (esposizione, colore, Q, glide W: Terrain Follow).
- **[✓]** `Engine.h`: il percorso del vento e le folate per cella sono tolti dal terreno (le pianure tacciono lì); terreno e vento si sommano per cella, poi un solo encoding. Bilancio delle celle basse fisso (0,05, come prima con Wind Level di default).
- **[✓]** Parametri: nuovo gruppo **W:** (11 controlli) separato da G/L/T/P; i 4 vecchi "L: Wind" spostati lì. L'ordine cambia: reinserire il plugin.
- **[ ]** Gli eventi non sono ancora riproducibili in modalità Project.

### Verifica dello strato vento (10:20)
- **[✓]** test_core tutti OK; burst_probe 0 burst; build VST3/CLAP OK (solo l'avviso `applyRules` non usato; `pkg-config` assente è innocuo).
- **[!]** In Reaper si vedono ancora i vecchi parametri, anche dopo clear cache/rescan. Il binario in `bin/` contiene già "W: Travel": Reaper carica una copia vecchia (da riavviare, o la copia in `~/Library/Audio/Plug-Ins` da aggiornare).
- **[?]** W rms nel test del motore: 0,021 → 0,067 con i default del vento (Level 0,1, Gust Max 0,5). Il vento rischia di coprire il terreno: da valutare all'ascolto.
- **[✓]** Nota di metodo: il salvataggio dei file avviene con latenza. Prima di ogni salvataggio aspettare qualche secondo e ricontrollare il file.

### Ascolto del vento (10:26) — VENTO CHIUSO
- **[✓]** Fondo, raffiche, movimento e convivenza con la deriva: tutti OK. Il vento **non scatta più**. Strato vento dichiarato ottimo e chiuso.
- **[!]** Il vento è più forte del resto del synth anche al minimo.
- **[✓]** Trim fisso −12 dB (×0,25) sulla normalizzazione del vento (Wind.h, SPEC §5.2). Default di Level/Gust Max invariati.

### GUI, fase 1 (10:35)
- **[?]** Richieste: due pannelli (pianeta + cella, regione come modalità), grafica vettoriale/a punti, controlli con feedback visivo, MIDI CC nascosti dalle automazioni.
- **[✓]** Decisioni: globo esterno come vista principale + tasto mappa az/el; pannelli affiancati sopra, controlli a schede G·L·T·W·P sotto (1200×800). Timbro "scarno": da migliorare dopo la GUI.
- **[✓]** `UIGeoSynth.cpp` (NanoVG): globo/mappa, cella/regione a punti, spettro, descrittori, cursori. `Engine.h`: istantanea `UiSnap` per la GUI (triple buffer dal worker), energia per cella e raffiche (atomici dall'audio). `Terrain.h`: accesso alle altezze dei campioni. `Wind.h`: posizioni delle raffiche. `PluginGeoSynth.cpp`: accesso diretto al motore. `DistrhoPluginInfo.h`: UI attiva, NanoVG, direct access.
- **[!]** MIDI CC: questa versione di DPF non ha un'opzione per toglierli (2080 parametri interni marcati automatizzabili + nascosti, DistrhoPluginVST3.cpp riga ~1722). Alternative: usare la versione CLAP in Reaper, oppure una patch di una riga a DPF.
- **[ ]** Makefile (a cura di Mattia): aggiungere `FILES_UI = UIGeoSynth.cpp`.

### Prova della GUI (11:06)
- **[✓]** Funziona molto bene.
- **[!]** Troppo piccola, e deve scalare con la finestra. In VST3 la lista dei MIDI CC resta tra le automazioni (in CLAP non c'è).
- **[✓]** Finestra ridimensionabile: default 1500×1000, minimo 900×600, proporzioni bloccate; tutto il disegno (testi, linee, punti) e i click scalano insieme.
- **[✓]** MIDI CC: patch opt-in a DPF (`DPF_VST3_HIDE_MIDI_CC_PARAMS`, in DistrhoPluginVST3.cpp): i 2080 parametri CC diventano nascosti e non automatizzabili, ma restano mappati (CC 120/123 funzionano ancora). Attenzione: `GeoSynth/dpf` punta alla cartella dpf di SpectralMangler, quindi la patch è condivisa; gli altri plugin non cambiano finché non definiscono la macro. Va riapplicata se si aggiorna DPF.

### Ascolto (11:19)
- **[✓]** Finestra scalabile OK, liste MIDI CC sparite in VST3, rotazione del globo corretta.
- **[!]** Equilibrio: il vento va bene solo fino a Level 0,03, poi copre tutto; il terreno resta molto basso.
- **[✓]** **P: Mix** (0 = solo terreno, 1 = solo vento, potenza costante) accanto a **P: Gain** (default 0 dB, prima −6), più +6 dB di make-up sul terreno. In totale il terreno sale di 12 dB. L'ordine dei parametri cambia: reinserire il plugin.
- **[!]** Timbro: i suoni impulsivi hanno personalità, i droni suonano tutti uguali ("contrabbasso sintetico"), come se le risonanze non avessero effetto.
- **[R]** Diagnosi (dal codice): nel modo continuo i risonatori sono eccitati dalla wavetable ad anello, che è periodica a f0. (1) I risonatori sono strettissimi (Q fino a 500) e possono solo **ripesare le armoniche** della wavetable; il loro peso a_k (0,2–0,5) si somma a Body·wavetable (0,5), quindi cambia lo spettro di pochi dB. (2) Lo spettro della wavetable cala più o meno come 1/k ed è simile per tutte le montagne, quindi le parziali alte (×7, ×11) ricevono quasi niente. (3) In inarmonico i risonatori cadono tra le armoniche e quasi non suonano. Risultato: si sente soprattutto la wavetable diretta (Body), simile ovunque. Nel modo impulsivo, invece, ogni risonatore suona libero con il suo decadimento: le parziali sono la personalità.

### Ricerca: eccitazione continua dei droni (11:23)
- **[✓]** Scelta: opzione C (ibrido intonato + strofinato).
- **[✓]** Ricerca in letteratura → BIBLIOGRAFIA §L: Stilson & Smith 1996 (BLIT), van den Doel, Kry & Pai 2001 (FoleyAutomatic, strisciamento sul profilo), Cook 1997 (PhISEM), Essl & Cook 1999 / Essl et al. 2004 (banded waveguides, arco su modi inarmonici), Avanzini, Serafin & Rocchesso 2005 (attrito + modi).
- **[✓]** Piano in SPEC §5.3: sorgente piatta (BLIT a f0) + archetto che striscia sul profilo dell'anello (Bow Speed, jitter ∝ rugosità) + Breath; incrocio L: Bow; Body ridotto; banda minima 1 Hz; misura della somiglianza tra droni in test_core.

### Implementazione §5.3 e ricerca sui risonatori (11:31)
- **[?]** Domanda: usare la morfologia come forma del risonatore? Oggi decide quali modi, non la forma del risonatore.
- **[✓]** Decisione: prima §5.3; i risonatori morfologici dopo, se §5.3 suona credibile.
- **[✓]** `Engine.h`: BLIT a f0 (intonato) + archetto sull'anello (strofinato) + Breath nei risonatori; la wavetable resta solo come Body; banda minima 1 Hz. `Params.h`: L: Bow, L: Bow Speed; Body 0,5 → 0,15. `test_core`: misura della somiglianza tra droni (correlazione degli spettri in terzi d'ottava, Bow 0 / 0,5 / 1).
- **[✓]** Ricerca → BIBLIOGRAFIA §M (Kac 1966; van den Doel & Pai 1998; Adrien 1991; smorzamento di Rayleigh; Lévy & Zhang 2009; Rausch et al. 2015) e proposta SPEC §5.4.

### Un solo volume (11:44)
- **[✓]** L'arco va bene così.
- **[!]** Il doppio controllo di volume non ha senso: un solo volume (Gain); Mix bilancia rumore e suono; vento e montagne alla stessa ampiezza prima del mix.
- **[✓]** AGC lento (τ 3 s) separato per terreno e vento sull'energia totale delle celle, al netto dell'inviluppo, congelato nel silenzio; poi Mix (potenza costante) e Gain × velocity. Tolti il make-up fisso del terreno e **W: Gust Max**; **W: Level → W: Calm** (fondo rispetto al picco delle raffiche, non più un volume). Vento calcolato in un buffer separato. Tool aggiornati (vento spento con Mix 0). Reinserire il plugin.

### Ascolto (11:51)
- **[!]** Le montagne non suonano più, anche con Mix = 0 (dopo l'AGC). Causa non ancora trovata leggendo il codice: aggiunta la diagnostica dell'AGC in test_core (energia misurata e guadagno di terreno e vento).
- **[?]** Richiesta: selezionare cella/regione col mouse e un controllo d'ascolto Cella/Regione/Globale; le modalità MIDI restano.
- **[✓]** SPEC §7.2: **P: Listen** (Global/Region/Cell) + **P: Focus Cell** (click sul pianeta), al posto di P: Solo Cell; il vento segue la maschera. GUI: pulsanti "ascolto" nell'intestazione del pianeta.

### Diagnostica (11:58)
- **[✓]** test_core tutto OK. Droni: correlazione media degli spettri Bow 0 → 0,71, Bow 0,5 → **0,50**, Bow 1 → 0,85 (l'ibrido è il più vario). AGC in drone: terreno energia 0,0015, guadagno 1,29; vento 0,0032, guadagno 0,88. **Offline, in drone, il terreno suona.** Con Mix 1 il vento si sente nel plugin.
- **[!]** burst_probe: 7 burst (2 tonali, 5 mare), prima 0. Causa probabile: la normalizzazione adattiva dell'archetto partiva dal primo campione e, al risveglio di una cella, amplificava molto → sostituita da una normalizzazione calcolata dal profilo (pendenza RMS × velocità), senza stato.
- **[?]** Silenzio nel plugin: offline non si riproduce in drone. Aggiunto un test in modo note (noteOn, Mix 0).

### Ascolto (12:21)
- **[✓]** Cella e Regione funzionano con note impulsive e tenute; le montagne suonano in drone; le celle si illuminano. (Il "silenzio" era il forte squilibrio con il vento.)
- **[!]** Il rumore è ancora molto più forte dei suoni: equilibrio buono con Mix ≈ 0,0x, cioè circa 20 dB di differenza. Togliere Breath dalle montagne.
- **[R]** L'AGC pareggiava l'**energia**, non la **sonorità**: un rumore che occupa molte bande critiche, nella zona dove l'orecchio è più sensibile (0,15–3,5 kHz), suona molto più forte di toni gravi (110 Hz e armoniche) della stessa energia (Zwicker; curve isofoniche).
- **[✓]** AGC di sonorità: 24 bande, pesatura A dimezzata, N = Σ(w·E)^0,3, g = (N_ref/N)^(1/0,6) (SPEC §0, BIBLIOGRAFIA §N). **L: Breath tolto** (le montagne non hanno rumore proprio). Reinserire il plugin.

### Ascolto (12:51)
- **[✓]** Molto meglio: con l'AGC di sonorità il bilanciamento terreno/vento è semplice da regolare con Mix.

### Risonatore morfologico (12:58)
- **[✓]** Decisione: prima il risonatore morfologico, poi la GUI fase 2.
- **[✓]** `Terrain.h`: modi propri della superficie di ogni cella (membrana sul sottocampione, rigidezza dalla pendenza, massa dall'altezza, bordo vincolato; autovalori con Householder + QL); mescolati ai picchi con **L: Morphology** (0,5). `Engine.h`: il worker continua finché restano celle da ricalcolare. `test_core`: test dei modi (finiti, crescenti, diversi tra celle, tempo di calcolo).

### Ascolto (13:40)
- **[✓]** Il risonatore morfologico funziona. Morphology non dà uno stacco timbrico molto evidente, ma c'è: va bene così.
- **[ ]** Per renderlo più marcato, in futuro: decadimenti per modo (Rayleigh: alti più brevi, β dalla rugosità), punto di contatto controllabile, più modi.

### GUI fase 2a (01/12, 10:35)
- **[✓]** Decisione: subito override per cella/regione (1) e mute/solo (3); i pennelli sul terreno (2) in sospeso.
- **[✓]** `Overrides.h` (struttura e testo dello stato), `Engine.h` (Bow/Body/Decay per cella, maschera mute/solo su terreno e vento, Morphology/eccitatore al terreno), `Terrain.h` (offset di Morphology ed eccitatore per cella), `PluginGeoSynth.cpp` (stato "cells"), `DistrhoPluginInfo.h` (WANT_STATE), `UIGeoSynth.cpp` (pannello override, marcatori su globo e mappa). SPEC §10.1.

### test_core (11:14)
- **[!]** Due test falliti: Region Fusion (isolate/proprie) e morfologia (modi finiti, rapporti crescenti). Build OK.
- **[R]** Fusion: il ricalcolo dei modi a budget (24 celle per calcolo) faceva dipendere le parziali dalla storia dei calcoli: due calcoli dello stesso terreno davano modi diversi. Viola anche la riproducibilità (SPEC §3.3).
- **[✓]** Modi ricalcolati per tutte le celle cambiate, ogni volta (confronto esatto). Tolleranza di convergenza QL 1e-15 → 1e-13; celle con autovalori non validi scartate e contate; test con diagnostica della prima cella non valida.

### test_core (11:53)
- **[!]** Morfologia: solo 60 celle su 92 con modi (nessun modo non valido). Fusion: "proprie conservate no".
- **[R]** (1) `updateModes` spostava il cursore di partenza durante il giro: alcune celle venivano calcolate due volte e altre saltate. (2) Modi quasi fermi nel punto di contatto davano parziali piccolissime (≈ −200 dB) che la fusione, riscalandole, portava a zero.
- **[✓]** Cursore fissato all'inizio del giro; modi sotto −60 dB rispetto al più forte scartati; ampiezze sotto 1e-5 (−100 dB) azzerate all'uscita.

### Prossimi passi
- [ ] test_core, poi prova degli override, mute/solo e salvataggio.
- [ ] Da tenere d'occhio: saturazione sulle montagne molto gravi (AGC fino a +24 dB) → limitatore d'uscita se serve.
- [ ] Build, ascolto (Mix/Gain, Bow, Listen, 4 montagne).
- [ ] Se §5.3 convince: risonatore morfologico (SPEC §5.4).
