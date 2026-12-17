# GeoSynth — Specifiche di progetto

Synth ambisonico di 7° ordine (64 canali, ACN/SN3D) in cui la morfologia di un terreno sferico definisce insieme timbro e distribuzione spaziale.

Formato: VST3 + CLAP (DPF). Target host: Reaper.

---

## 0. Gerarchia dei controlli
I parametri sono ordinati e prefissati per livello; le procedure generative vanno dal globale al locale:
- **[G] globali**: seed, ottave, scala, rugosità, ridged, mare, rotazione, strato di regole (Influence, Coherence, Chains, Cliffs, Rule Strength), confini dei tipi → divisione in tipi e regioni e transizioni.
- **[L] locali**: quantità dei tipi (Land Mass, Relief), contrasto, timbro per tipo/cella (tilt, parziali, picchi, battimenti, chiarezza, anello, corpo, respiro), Region Fusion, eccitatore. Il controllo fine per regione e poi per cella arriva con l'editing della GUI (override per cella salvati nello stato).
- **[T] temporali**: clock, velocità, deriva, tettonica, placche, erosione, **Smoothness** (ex Morph Time).
- **[W] vento** (strato separato, §5.2): Calm (fondo rispetto al picco delle raffiche), Gustiness, Gust Length, Gust Size, Travel, Spread, Turbulence, Turb Rate, Colour, Terrain Follow. Il vento non dipende da Smoothness: segue il terreno con il suo glide (Terrain Follow).
- **[P] esecuzione**: **Gain** (l'unico volume, default 0 dB, con la velocity) e **Mix** (0 = solo terreno, 1 = solo vento, potenza costante √2·cos / √2·sin). Prima del mix terreno e vento sono portati alla **stessa sonorità percepita** (non alla stessa energia: a parità di energia il rumore a banda larga del vento suonava ~20 dB più forte dei toni gravi del terreno). Per ciascuna sorgente, sulla sua somma W: 24 bande log (50 Hz – 16 kHz, Q 4), energia per banda con pesatura A a metà (in dB), media lenta τ 3 s al netto dell'inviluppo e congelata nel silenzio; sonorità N = Σ_b (w_b·E_b)^0,3 (legge di Stevens, somma per bande alla Zwicker); guadagno g = (N_ref/N)^(1/0,6), tra −42 e +24 dB, N_ref = tono a 1 kHz con W rms 0,05 (BIBLIOGRAFIA §N). Nessun altro controllo è un volume: W: Calm è il rapporto fondo/raffiche. Drone, gain, inviluppo, detune, strike, solo, modalità MIDI.

**Smoothness** (s): nessun cambio è un gradino. Parametri di terreno → glide di parziali, altezza, volume, quota vento, wavetable (τ = Smoothness, rapporti τ/2). Parametri continui non di terreno → one-pole per chunk con τp = max(20 ms, 0,2·Smoothness). Cambi d'eccitatore (continuo ↔ impulsivo ↔ vento) → incrocio in τ: l'eccitazione continua scala con (1−p), i colpi con p, la banda è interpolata in log tra quella della chiarezza e 1/(π·Decay).

## 1. Principio
- La sfera è lo spazio acustico 3D; ogni punto della superficie è una direzione.
- Il terreno espanso in armoniche sferiche: l ≤ 7 = informazione spaziale, l > 7 = informazione timbrica.
- Il timbro è definito su tutta la sfera; il MIDI sceglie **cosa ascoltare**.
- **Le celle non si muovono mai.** Il movimento percepito nasce solo dall'evoluzione del terreno (erosione, tettonica) che modella il timbro su più celle: timbro = movimento.
- **Principio del pianoforte (utente)**: un pianoforte lontano è uno strumento unico; con la testa nella cassa armonica si sente la direzionalità delle singole corde e risonanze. Allo stesso modo i **continenti/regioni** devono comportarsi come **macro-timbri spazialmente larghi**, mentre le **montagne isolate** sono **sorgenti puntiformi**.
- **Planetario**: l'ascoltatore è al centro, dentro il pianeta. Ogni cella proietta verso l'interno, dalla propria direzione. Il rilievo è rappresentato verso l'esterno solo per comodità di editing.

## 2. Griglia
- Poliedro di Goldberg, T = 9 → **92 celle** (80 esagoni + 12 pentagoni obbligatori).
- Cella ≈ 0,137 sr ≈ 24° di diametro equivalente (≈ risoluzione del 7° ordine).
- Centri fissi → matrice di encoding 92×64 precalcolata.
- Nota: 92 centri non sono un 14-design → OK per l'encoding, NON come quadratura. La SH-transform del terreno si fa sulla mesh fine con pesi d'area (vedi BIBLIOGRAFIA B2, A4).
- Grafo di adiacenza precalcolato (per cluster, ridge, bacini).

## 3. Terreno
- Rumore 3D campionato sulla sfera (no cuciture/poli): fBm simplex, ridged multifractal (catene), Worley (crateri), domain warping.
- Mesh geodetica ~40k vertici (~400 campioni/cella).

### 3.1 Editing statico
- Pennelli: alza, abbassa, smussa, appiattisci, rumore.
- Selezione cella singola, copia/incolla celle.
- Descrittori della cella selezionata in tempo reale.
- **Gesti a traiettoria**: un pennello può seguire una traiettoria predefinita sulla sfera (cerchio, spirale di Archimede, rosa, Lissajous, random walk, Hénon, Rössler; parametro continuo periodico ↔ caotico).
- **Trasformazioni del gesto**: rotazione, scala, feedback, bit reduction, freeze.
- Ogni gesto viene applicato alle celle che attraversa come **un unico evento atomico** (un solo undo, una sola modifica allo snapshot in modalità Project).

### 3.2 Evoluzione autonoma (velocità impostabile + freeze)
- **Tettonica**: placche Voronoi con polo di Eulero; convergenza → creste, divergenza → rift. Le feature migrano tra celle → movimento spaziale del suono.
- **Erosione termica** (continua, economica) e **idraulica** (gocce, basso rate).
- **Deriva noise 4D** (tempo come 4ª dimensione).
- Opzionale: reaction-diffusion / automi cellulari.
- Gira in **worker thread del plugin** (anche a editor chiuso). Ricalcolo descrittori solo su celle dirty.

### 3.3 Riproducibilità
- Stato salvato: snapshot iniziale (~160 KB) + seed + parametri.
- Modalità **Project**: t_sim = ∫ velocità · dt sul transport del DAW (velocità automatizzabile).
- Passo fisso, PRNG counter-based (PCG/Philox, chiave = seed + indice passo), nessuna riduzione multithread a ordine variabile.
- Seek: checkpoint in cache ogni N s di simulazione.
- Modalità **Live**: evoluzione libera.
- **Bake**: congela lo stato corrente come nuovo snapshot iniziale.
- In Project, gli edit modificano lo snapshot iniziale → ricalcolo.

### 3.4 Evoluzione implementata: forma chiusa (decisione: "A ora, B dopo")
- Il terreno è una **funzione del tempo evolutivo τ**, quindi è riproducibile per costruzione: stesso τ → stesso terreno, seek istantaneo, nessun checkpoint. Checkpoint e Bake (§3.3) restano per la futura simulazione iterativa (B).
- **Deriva** (Drift): ogni ottava del noise scorre nel proprio dominio lungo una direzione fissa (dal seed) → morph continuo.
- **Tettonica** (Tectonics, Plates): placche = Voronoi di centri che ruotano attorno a poli di Eulero casuali (velocità fino a 0,02 rad/s × Tectonics). Il terreno di base viene trasportato dalla placca (si campiona nella posizione a riposo), con fusione morbida sul confine. Sui fronti **convergenti** cresce una catena, su quelli **divergenti** si apre un rift. Il rilievo cresce con lo spostamento accumulato.
- **Erosione** (Erosion): diffusione, cioè l'ampiezza dell'ottava o viene moltiplicata per exp(−k·τ·4^o): il dettaglio fine si leviga prima.
- **Orologio** (Evo Clock): **Live** = τ avanza con l'audio × Evo Speed; **Project** = τ = secondi del transport × Evo Speed (fermo = fermo; riproducibile); **Manual** = τ = Evo Time (automatizzabile). Evo Speed = 0 → congelato.
- Il worker ricalcola il terreno quando τ cambia, al massimo **Evo Update** volte al secondo (default 10 Hz). La pendenza si calcola dai campioni vicini (nessuna valutazione extra del noise).
- **Morph Time** (default 1,5 s): costante di tempo con cui ampiezze delle parziali, volume e altezza della cella seguono il terreno; i rapporti scivolano in metà tempo. Picchi che migrano tra armoniche → glissandi.
- **Slot fissi in modalità armonica**: lo slot è il numero d'armonica, quindi una parziale non salta mai di slot durante l'evoluzione (niente glissandi spuri). In modalità inarmonica gli slot restano ordinati per frequenza.
- **Nascita morbida dei picchi**: l'ampiezza di un picco cresce con smoothstep tra soglia e 2×soglia di prominenza. L'energia della cella è scalata da L = min(1, √(energia dei picchi / 0,01)), quindi una cella con soli picchi deboli o nascenti resta piano e non viene "gonfiata" dalla normalizzazione.
- **Velocità di base rallentate** dopo il primo ascolto: placche 0,006 rad/s, deriva 0,015, erosione 0,003 (a parametro = 1, Evo Speed = 1).
- Nota: in Project, automatizzare Evo Speed fa saltare τ (τ = tempo × velocità, non integrale). Per un controllo fine usare Manual + automazione di Evo Time.

### 3.5 Evoluzione delle tile (automa cellulare)
Le tile a τ = 0 (WFC, §4.3) evolvono per generazioni n = ⌊τ/10⌋ con regole locali deterministiche (dado = hash(seed, n, c)):
**deriva** (la cella copia il tipo della vicina a monte rispetto a una rotazione globale con asse dal seed → le regioni scorrono sulla sfera, p = 0,6·Drift), erosione (tipo ≥ Hill con ≥ 2 vicine più basse → −1, p = 0,3·Erosion), tettonica (Plain..Mountain accanto a Mountain/Summit → +1, p = 0,25·Tectonics; sollevamento spontaneo di Plain/Hill p = 0,02·Tectonics), mare (pianura costiera ↔ canyon con ≥ 3 vicine di terra, p = 0,1·Drift).
Il bersaglio d'altezza è la media tra generazione n e n+1 pesata da smoothstep(frac). Le celle restano ferme: si muovono i tipi. Udibile con Rule Strength > 0 ed Evo Speed > 0 (Speed 10 → una generazione al secondo).

## 4. Descrittori → parametri (per cella, control-rate)

| Morfologia | Calcolo | Parametro |
|---|---|---|
| altezza max/media | max, media | volume |
| numero picchi | massimi locali | numero parziali |
| altezza picco | valore al massimo | ampiezza parziale |
| distanza picco–centro | geodetica | frequenza parziale (vedi §6) |
| pendenza media | gradiente | tilt spettrale |
| acutezza vette | laplaciano al picco | banda/Q parziale |
| rugosità | RMS componente HF | mix rumore / inarmonicità |
| anisotropia creste | structure tensor | modulazione / spread |

### 4.1 Tipi di terreno, regioni, transizioni (modello "Civilization")
- Altezze normalizzate 0..1 su tutta la sfera. Il rilievo **macro** (prime 2 ottave, ≈ scala delle celle / l ≤ 7) dà **picco** e **valle** effettivi; il dettaglio **micro** (ottave successive) dà la rugosità, cioè il timbro.
- Parametro **Scale**: dimensione di continenti e catene.
- **Altezza assoluta** h = picco macro (0..1). Il **Sea Level** decide solo cosa tace (picco ≤ Sea → Canyon, con 0,05 di dissolvenza costiera); non rinormalizza le altezze, quindi alzare il mare spegne le pianure e lascia le cime intonate.
- **Volume** = h^contrasto (**Height Contrast**, default 2): le cime dominano sulle pianure.
- **Tipo di cella** da h assoluta:

| Tipo | range h di default (min–max, parametri) | Suono |
|---|---|---|
| Canyon | 0 | silenzio |
| Pianura | 0 – 0,25 | rumore filtrato/tiltato ("vento") |
| Collina | 0,25 – 0,5 | bande che si stringono |
| Montagna | 0,5 – 0,8 | parziali riconoscibili |
| Vetta | 0,8 – 1 | parziali chiare |

- **Confini linkati (decisione):** 3 parametri, Plain|Hill, Hill|Mountain, Mountain|Summit. Il massimo di un tipo è il minimo del successivo e i confini restano ordinati per costruzione, quindi non ci sono buchi né sovrapposizioni. Pianura parte sempre da 0 (sopra il mare), Vetta arriva sempre a 1. h = 0 → Canyon, ed è l'unica fonte di silenzio.
- **UI:** un unico slider orizzontale su una riga con 3 maniglie (4 segmenti colorati: Pianura, Collina, Montagna, Vetta). Il segmento del mare si può mostrare a sinistra, collegato al Sea Level.
- Il suono dipende da h in modo **continuo**: i tipi servono per regioni e transizioni, non introducono gradini timbrici.
- Default: Scale 2, Sea 0,35.

- **Regione** = celle adiacenti dello stesso tipo (componente connessa sul grafo). Una regione si comporta come un'unica entità timbrica (parametri condivisi) ma resta composta da voci decorrelate, così conserva l'estensione spaziale.
- **Transizioni tra tipi diversi** (proposte, da definire):

| Coppia | Risultato | Idea sonora |
|---|---|---|
| Montagna + Montagna | catena | regione estesa, timbro condiviso |
| Montagna + Canyon | scogliera | confine netto (slope → 0), transitorio brillante |
| Pianura + Canyon | costa | confine morbido |
| Collina + Montagna | pedemontana | interpolazione (slope → 1) |

### 4.2 Region Fusion (implementato, principio del pianoforte) — terza versione
- Ogni cella (non pianura) **tiene le proprie parziali** e **aggiunge le parziali comuni** della regione, cioè le 8 più forti in media sulle sue celle (l'"accordo" della regione). Energia = proprie + f · comuni, poi riportata all'energia originale della cella.
- Peso f = **Region Fusion** × (1 − 1/dimensione della regione). A f = 1: metà energia propria, metà comune → timbri diversi con caratteristiche comuni.
- Wavetable ad anello: miscela con la media della regione al massimo al 50 %, RMS 0,707.
- Montagna isolata (regione di 1 cella): f = 0, timbro proprio → sorgente puntiforme.
- Voci decorrelate (rumore, fase iniziale della wavetable, detune per cella), quindi la regione resta larga.
- Versioni scartate: v1, miscela/sostituzione delle parziali (a Fusion = 1 celle identiche, mono-timbro largo); v2, fusione del solo inviluppo per bande di 1/2 ottava (con 2–3 picchi per cella la normalizzazione dell'energia annullava l'effetto: inudibile).

### 4.3 Strato di regole — ibrido "roguelike" (implementato)
- **Tile per cella**: 5 tipi scelti con un **WFC morbido** sul grafo delle 92 celle (BIBLIOGRAFIA J1):
  - pesi iniziali = frequenze globali (**Land Mass**: terre emerse; **Relief**: quota di montagne/vette) × spinta verso il tipo suggerito dal noise (**Noise Influence**);
  - matrice di adiacenza W: stesso tipo ×(1 + 6·**Coherence**) → regioni grandi; montagna–montagna/vetta +**Chains** → catene; montagna/vetta–mare = 0,05 + 1,5·**Cliffs** → scogliere rare o frequenti; pianura–mare 2 (coste); vetta–pianura 0,3 (si sale per colline); collina–montagna 1,5;
  - collasso deterministico dal seed: cella a entropia minima → tipo campionato → pesi delle vicine moltiplicati per W.
- **Guida del terreno continuo** (**Rule Strength**): **solo il rilievo macro** (volume, tipo, regioni) viene spinto verso l'altezza tipica della tile (centro del range del tipo; canyon sotto il mare), con pesi gaussiani verso la propria cella e le vicine (σ ≈ 7°), quindi senza gradini. **Picchi, timbro, anello e rugosità restano del noise**, quindi rispondono ai parametri di generazione e all'evoluzione. (Prima versione, scartata: il bias anche sul campo completo creava picchi statici al centro delle celle che dominavano il timbro.)
- **Tile in cache, calcolate a τ = 0**: si ricalcolano solo quando cambia un parametro di generazione o di regola, mai per l'evoluzione (un WFC ricalcolato a ogni passo ricollassava molte tile di colpo → salti e raffiche).
- La normalizzazione delle altezze non viene ricalcolata (tile e noise sono entrambi in 0..1).
- **Region Fusion con template di regione**: le parziali comuni non sono più la media delle celle ma un **template generato dalle regole** (tipo della regione + seed + cella-ancora): 3–6 parziali in una fascia tipica del tipo (colline basse, montagne medie, vette alte). La wavetable comune è quella della **cella più alta** della regione (la media delle wavetable si annullava in parte per gli sfasamenti).
- Rule Strength decide l'equilibrio: 1 = mappa fissata dalle regole (l'evoluzione cambia il timbro, non la geografia dei tipi); 0 = geografia libera, che evolve col noise.

## 5. Motore per cella

### 5.1 Sorgente–filtro ed eccitatore (implementato)
- **Lettura ad anello → wavetable**: per ogni cella non pianura si leggono 128 punti su un anello di raggio **Ring Radius** × raggio della cella, attorno al centro di riferimento (Peak Centre). Altezze del terreno completo, media tolta, DFT, mip-map band-limited a 48/24/12/6/3/1 armoniche (livello scelto in modo che nessuna armonica superi 20 kHz), RMS 0,707. Un anello piatto dà un seno. La wavetable si ricalcola con il terreno, quindi evolve.
- **Architettura per cella** (sorgente–filtro):
  - **Continuous**: la wavetable (intonata su f0) eccita i risonatori dei picchi (formanti della montagna), più un filo di rumore (**Breath**), più il corpo diretto (**Body**).
  - **Pulse**: impulsi nei risonatori. Le celle impulsive hanno banda B = 1/(π·**Pulse Decay**), cioè un decadimento esplicito, indipendente dall'altezza: con la banda dell'altezza le risonanze larghe (Q 2–20) decadevano in pochi ms e gli impulsi erano inudibili. Le celle impulsive **non hanno alcuna eccitazione continua** (Breath = 0): anche poco rumore in risonatori con B < 1 Hz diventa un tono sostenuto ad attacco lento. L'impulso ha attacco e decadimento rapidi; la coda è solo la risonanza propria del risonatore. Il colpo non è un impulso di un campione (click a banda piena) ma un **martelletto**: un impulso a finestra di Hann lungo **Pulse Hardness** ms (default 1), a somma unitaria. Per ogni parziale si compensa il passa-basso della finestra, W(f)/W(0) = sinc(fT)/(1 − (fT)²), fino a +12 dB: il martelletto ammorbidisce l'attacco senza spegnere le parziali (corto = brillante, lungo = morbido e più cupo in alto). Con Pulse Rate alto l'ampiezza è compensata con 1/√(rate·decadimento): cresce la densità, non il volume. I colpi sono **per regione**: un evento di Poisson a **Pulse Rate** (default 0,5 Hz) colpisce insieme tutte le celle impulsive della regione (una regione = uno strumento), con ampiezza = altezza × (0,6…1) × (1 + folata). Si aggiungono i colpi alla nascita di un picco (evoluzione) e al note-on. Con colpi indipendenti per cella (~80 celle × fino a 8 Hz, code di 0,5 s) gli eventi si fondevano in una nuvola sostenuta.
  - **Random**: ogni **regione** è impulsiva con probabilità **Pulse Probability**. La scelta usa la cella con indice minimo della regione, quindi è deterministica dal seed e coerente per regione.
  - Le pianure restano a rumore (vento) in tutte le modalità.
- **Strike**: colpo d'attacco al note-on sulle celle continue (le impulsive ricevono un colpo pieno), proporzionale all'altezza.
- Ingressi dei risonatori calibrati separatamente: rumore → RMS 1, tono → guadagno 1 al centro della banda, impulso → oscillazione d'ampiezza ~1.

### 5.0 Banco di risonatori (implementato)
Solo percorso tonale (il vento è lo strato separato di §5.2): guadagno × (1−windEx)·[(1−w)+w·0,05], con w = (1−h)^γ; le pianure tacciono qui. Gli slot 27..31 sono ancora calcolati dal terreno ma non suonano. Tutti gli stati di glide si aggiornano anche quando la cella tace e partono dal terreno al primo blocco.

- Ogni parziale k è un passa-banda (RBJ, picco 0 dB) eccitato dal rumore bianco della cella.
- Banda relativa: bw(h) = 0,002 + 0,998·(1 − h)^γ (γ = **Clarity Curve**). h = 0 → circa 1 ottava (vento); h = 1 → 0,2 % (parziale chiara).
- Guadagno di ogni risonatore normalizzato sulla banda (RMS costante): G_k = a_k · 0,707 / (σ·√(π·B/fs)).
- Numero di risonatori adattivo: min(8, P) + (P − min(8, P))·h.
- ~~Vento (opzione c)~~ (sostituito da §5.2): quota ventosa della cella windy = (1 − h)^γ. Guadagno della cella × [(1 − windy) + windy · L], con L = **Wind Level** (default 0,05) che sale fino a **Wind Gust Max** (default 0,3) durante le folate. Le folate sono rumore lento per cella a **Wind Rate**, di cui si usa solo la parte positiva; intensità = **Wind Gustiness** × (0,3 + 0,7 × rugosità). La folata sposta anche lo spettro del vento dell'1 %. Si sommerà all'evoluzione del terreno.
- **[P] Tornado** (futuro): evento raro (Poisson), forte e ampio, che attraversa un gruppo di celle.
- Da fare: frequenze dai picchi (mappatura radiale, §6), transienti/formanti dalla rugosità, fondo di rumore dalla valle.

- **Wavetable da orbita chiusa** attorno al centro (periodica per costruzione; raggio orbita = parametro). È una lettura interna: non sposta la cella.
- **Cella piatta = canyon = silenzio** (altezza 0 → ampiezza 0).
- **Banco additivo/risonante** dai picchi; picchi → parziali per **accumulo a istogramma** (indipendente dall'ordine di lettura).
- **Rumore** pesato dalla rugosità; parametro **larghezza del centroide** (rumoroso ↔ intonato) legato alla rugosità.
- **Anti-aliasing alla fonte**: nessuna parziale sopra min(20 kHz, 0,45·fs); wavetable band-limited (mip-map per ottava). Nessun wrap-around agli estremi dello spettro.
- Celle inattive sospese.
- Solo sintesi: nessun ingresso audio esterno.

### 5.2 Vento a eventi — strato separato (implementato, Wind.h)
Il vento è un **secondo strumento in parallelo** al terreno, non più un tipo di cella: il tipo cambiava a ogni passo dell'automa e il vento "scattava". Le due uscite si sommano per cella e passano per un solo encoding ambisonico. Il vento suona con l'inviluppo della nota/drone, su tutto il pianeta (ignora la selezione MIDI; rispetta Solo Cell).
- **Terreno → vento, solo lento**: esposizione per tipo (Pianura 1, Collina 0,55, Montagna 0,2, Vetta 0,08, Mare 0,1), colore fc0 = 150 Hz·2^(3,5·costa + 0,7·rugosità ± 0,3) e Q = 1,5 + 5·montagne vicine. Tutti e tre scivolano con **W: Terrain Follow** (default 6 s, Q e colore in log).
- **Nascita**: Poisson, 2·**Gustiness** raffiche/s, posizione = cella estratta con peso esposizione²; al massimo 32 raffiche.
- **Inviluppo** (K3): U(t) = U_g·½(1 − cos(2π t/T)), T = **Gust Length**·2^(±1), U_g ∈ [0,5, 1]. Nasce e muore a zero: nessun gradino.
- **Trasporto** (Taylor, K1): rotazione lungo un cerchio massimo, direzione zonale (attorno all'asse verticale) deviata di ±**Spread**·180°, velocità **Travel**·(0,7…1,3) °/s (segno = verso).
- **Crescita ed estinzione** (fetch): l'energia della raffica insegue l'esposizione della cella che sorvola (τ 1,5 s): cresce sulle pianure, muore su montagne e mare.
- **Copertura**: gaussiana sull'angolo, σ = **Gust Size**; u(c) = Σ U·copertura (max 1,5).
- **Suono**: per cella rumore → 3 passa-banda (centro ±0,75 ottave, RMS normalizzati). Livello = esposizione·[Level + (Gust Max − Level)·min(1,u)³] (K6) × (1 + 0,5·**Turbulence**·t), con t rumore lento a due poli a **Turb Rate**. Centro = fc0·2^(**Colour** + u + 0,1·Turbulence·t) (Strouhal: un'ottava per u = 1). Normalizzazione 0,25·0,707/√max(4, Σ esposizione²) (−12 dB per l'equilibrio con il terreno).
- Con Gustiness 0 resta il fondo (Level) con la turbolenza.
- Da fare: deviazione delle raffiche attorno alle montagne; eventi riproducibili in modalità Project; Tornado.

### 5.3 Eccitazione continua "intonato ↔ strofinato" (implementata, da ascoltare)
Problema (ascolto 30/11): i droni suonano tutti uguali. Nel modo continuo i risonatori sono eccitati dalla wavetable ad anello: possono solo ripesare le sue armoniche, lo spettro della wavetable (~1/k, simile ovunque) e Body dominano, i modi inarmonici quasi tacciono. Nel modo impulsivo invece ogni risonatore suona libero: quella è la personalità.
Principio: **la sorgente deve essere piatta, la personalità la danno i risonatori** (sorgente–filtro). Tre eccitazioni sommate, per cella:
- **Intonato** (BIBLIOGRAFIA L1): treno d'impulsi a banda limitata (BLIT) a f0, tutte le armoniche a ampiezza 1 → ogni parziale armonica esce con la sua ampiezza a_k reale; formanti e picchi si sentono come nel modo impulsivo, ma sostenuti.
- **Strofinato** (L2, L3): l'archetto striscia sul profilo dell'anello della montagna. Si legge la wavetable ad anello a una velocità propria (**Bow Speed**, Hz, indipendente dal pitch), con una velocità che fluttua (jitter ∝ rugosità); se ne prende la derivata (il profilo diventa forza), normalizzata in RMS, e la si manda nei risonatori. Eccita anche i modi **inarmonici**; la grana dipende dal terreno.
- ~~Breath~~: tolto (30/11), le montagne non hanno rumore proprio.
- Incrocio con **L: Bow** (0 = intonato, 1 = strofinato, potenza costante; default 0,5 = opzione C).
- La wavetable resta solo come strato diretto (**Body**, default 0,5 → 0,15).
- Banda minima dei risonatori nei droni: 1 Hz (attacco ≤ ~0,3 s invece di 1,4 s a 110 Hz).
- Il modo impulsivo non cambia.
- Verifica: test_core misura quanto si somigliano gli spettri dei droni tra celle diverse (correlazione media), prima e dopo; burst_probe; ascolto di 4 montagne diverse.
- Futuro: arco non lineare stick-slip (L4, L5) se quello stocastico non basta.
- Implementazione: BLIT con due rotatori (niente trigonometria per campione), N = ⌊fc/f0⌋ armoniche; archetto con mip-map propria (scelta su Bow Speed × 1,6), velocità × (1 + (0,1 + 0,6·rugosità)·rumore lento ~3 Hz), derivata normalizzata con RMS mobile e limitata a ±4σ; senza wavetable l'archetto usa rumore bianco. Parametri **L: Bow** (0,5) e **L: Bow Speed** (60 Hz).

### 5.4 Risonatore morfologico (implementato, da ascoltare)
Oggi la morfologia decide *quali* modi (picchi → frequenze, prominenza → ampiezze, altezza → banda), ma ogni risonatore è un passa-banda generico. Proposta: i risonatori della cella sono i **modi propri della sua superficie** (BIBLIOGRAFIA §M).
- Mesh: i ~220 campioni della cella e i loro vicini (già in Terrain). K = Laplaciano pesato (rigidezza dalla pendenza), M = masse dall'altezza; bordo della cella vincolato (Dirichlet). Problema K·u = λ·M·u, primi 16–27 modi (Lanczos sparso, oppure denso su ~60 punti).
- Frequenze: f_j = f0·√(λ_j/λ_1). Ampiezze: |u_j(punto di contatto)| con il punto = picco principale o un nuovo controllo "dove suoni" (M2). Decadimenti: Rayleigh α + β·ω² con β dalla rugosità (M4).
- Incrocio con i picchi attuali (nuovo controllo L: Morphology); ricalcolo solo delle celle cambiate, poche per ciclo del worker (M6).
- Implementazione (Terrain.h): sottocampione fisso di ≤ 48 campioni per cella, 6 vicini più prossimi simmetrizzati; k_ij = (1 + 3·|Δh|/Δh_max)/d²; m_i = 0,5 + 1,5·h_i (h normalizzata nella cella); molla a terra = rigidezza media per i nodi oltre 0,8·raggio; Householder + QL (Numerical Recipes); 16 modi. Ampiezza = |u_j| nel punto più alto × rapporto^(−tilt). **L: Morphology** (0,5): energia (1−m) ai picchi, m ai modi. Armonico: ogni modo va nell'armonica più vicina; inarmonico: rapporti esatti. Ricalcolo quando l'altezza di un nodo cambia più di 0,01: tutte le celle alla prima volta (~30–40 ms), poi al massimo 24 per calcolo, con il worker che continua finché ne restano. Decadimenti per modo (Rayleigh): non ancora.

## 6. Pitch

### 6.0 Picchi → parziali (implementato)
- **Picco** = massimo locale del terreno completo (macro + micro) rispetto ai 6 campioni più vicini, con **prominenza locale** ≥ **Peak Threshold**. Prominenza locale = h − minimo entro 4° (approssimazione di Kirmse & de Ferranti 2017). Al massimo 32 picchi per cella, i più prominenti.
- **Distanza normalizzata** dN = distanza geodetica dal centro di riferimento / raggio della cella. Centro di riferimento = miscela tra centro geometrico e baricentro dei picchi (**Peak Centre** 0..1).
- **Armonica** (default): k = 1 + round(dN·(P − 1)); i picchi che cadono sulla stessa armonica si sommano in energia (istogramma).
- **Inarmonica**: r = 2^(**Peak Octaves**·dN), più un detune di ±5 cent dato dall'angolo attorno al centro.
- Ampiezza = prominenza × r^−α (tilt dalla pendenza), energia normalizzata.
- Cella senza massimi interni ma con rilievo (sale verso il bordo): il punto più alto della cella vale come picco, con prominenza = dislivello.
- Ogni cella di tipo **Pianura**, e ogni cella **piatta** (dislivello < 0,05), è una **pianura ventosa** (i piccoli picchi delle pianure non diventano parziali): banco di 5 bande (centro ±2 ottave, gaussiano) in **Hz assoluti**, cioè il vento non segue il pitch MIDI. Il colore dipende dalla geografia (distanze sul grafo delle celle):
  - centro del vento = 180 Hz · 2^(4·costa + rugosità ± 0,5), con costa = exp(−(distanza dal mare − 1)/2): vicino al mare fruscio alto, nell'entroterra rombo basso;
  - Q delle bande = 0,8 + 5·exp(−(distanza dalle montagne − 1)/1,5): vicino alle montagne fischio a banda stretta;
  - le folate alzano il centro fino al +6 %; la pianura è tutta vento (livello Wind Level → Gust Max).
- **Slot riservati**: 0..26 = parziali × f0, 27..31 = bande del vento. Una cella che passa da picchi a pianura (o viceversa) sfuma tra slot diversi.
- **Tilt più dolce**: α = 1,5 − 1,5·tilt·pendenza (prima 2,5 → 0,5), così le parziali alte restano udibili e il centroide varia di più tra le celle.
- **Battimenti (inarmonica)**: ogni picco riceve un gemello detunato di **Beat Detune** × (0,3 + 0,7·rugosità) cent, con ampiezza **Beating** × originale.
- **Tipi misurati sopra il mare:** h_rel = (picco − Sea)/(1 − Sea) per la classificazione; la chiarezza dei risonatori resta sull'altezza assoluta.
- Le frequenze sono ordinate crescenti; il numero di risonatori adattivo prende le più gravi.
- **Fundamental** (0..1): aggiunge il rapporto 1 con ampiezza = livello × parziale più forte (se la lista è piena sostituisce la più debole). Default 0.

- **Mappatura radiale**: f = f0 · r(d), d = distanza geodetica picco–centro (centro grave, bordo acuto).
  - Armonica: k = 1 + round(d/R · (K−1)).
  - Inarmonica: r = 2^(ottave · d/R).
  - Centro di riferimento: geometrico oppure baricentro dei picchi.
  - Picchi equidistanti: posizione angolare → lieve detune (battimenti).
- **f0**: sorgente per voce di keymap = fisso / nota→scala / terreno (altitudine media).
- Accordature: Scala (.scl/.kbm) + MTS-ESP.

## 7. MIDI
- **Canale 1 = pitch**, **canale 2 = modalità**.
- Ch2: imposta la selezione attiva (latch o hold).
- Ch1: ogni nota suona sulla selezione attiva **al suo note-on** (snapshot della selezione → polifonia coerente).
- **Focus = cella 0**: è sempre la stessa cella e punta sempre al frontale (az 0°, el 0°). La griglia è solidale con l'ascoltatore. Per portare un'altra parte del terreno davanti si **ruota il terreno** sulla griglia fissa. Rotazione automatizzabile, via UI/CC/MPE.
- Orientamento della griglia: un **esagono** centrato sul frontale (6 vicine simmetriche).
- **Keymap** (128 voci per canale): modalità, raggio, conteggio, offset focus, inviluppo, sorgente pitch. Velocity/aftertouch → guadagno o raggio.
- Ogni note-on = gesto con pesi w[92] + inviluppi; guadagno cella = max dei gesti attivi.

### 7.0 Implementazione (fase 2)
- **Keymap di default sul canale 2** (indipendente dall'ottava, nota % 12): C Single · C# Cluster · D Random · D# Ridge · E Isoline · F Region · F# Band · G Hemisphere · G#/A/A#/B Planet. Prima di qualsiasi nota sul canale 2 la modalità è Planet.
- **Mode Hold**: off = latch (la modalità resta), on = vale finché il tasto è premuto, poi si torna a Planet.
- Parametri: Cluster Rings, Random Count / Random Radius (dal frontale), Ridge Length, Isoline Width, Band Width / Band Angle.
- Il canale 1 è ancora monofonico (ultima nota); ogni note-on prende lo snapshot della selezione. Random rigenera la scelta a ogni note-on del canale 1 e a ogni nota del canale 2.
- In Drone la selezione segue i parametri dal vivo.
- Normalizzazione 1/√(celle attive **selezionate**).
- **Bacino** (spartiacque) non è ancora implementato; c'è al suo posto **Region** (la regione della cella 0, cioè il macro-timbro).
- **[P]** Polifonia; onset ritardato per anello nel Cluster; Bacino vero (Priority-Flood).

### 7.1 Modalità di selezione
| Modalità | Celle |
|---|---|
| Single | cella più vicina al focus |
| Cluster | focus + k anelli (opz. onset ritardato per anello) |
| Random | n celle casuali entro raggio R, rigenerate a ogni note-on |
| Ridge | percorso di cresta dal focus |
| Isoipsa | celle con altezza in [h1, h2] |
| Bacino | celle dello stesso spartiacque |
| Fascia | celle lungo un cerchio massimo orientabile |
| Emisfero | celle con dot(centro, focus) > 0 |
| Pianeta | tutte le 92 celle |

### 7.2 Ascolto: Globale / Regione / Cella (implementato)
- **P: Focus Cell** (0–91) = la cella scelta col mouse sul pianeta (click); la sua regione è quella delle celle contigue dello stesso tipo.
- **P: Listen**: **Global** = selezione MIDI attuale (modalità del canale 2, default Pianeta); **Region** = solo la regione della cella scelta (1/√celle); **Cell** = solo la cella scelta. Sostituisce P: Solo Cell. Il vento segue la stessa maschera (in Global è su tutto il pianeta).
- GUI: tre pulsanti "ascolto" nell'intestazione del pianeta; Regione/Cella aprono anche la vista corrispondente.

## 8. Sidechain — rinviato
- Per ora solo sintesi; nessuna mappatura di suoni esterni.

## 9. Spazializzazione ("planetario")
- Nessuna traiettoria spaziale: ogni cella **proietta** il proprio suono dalla propria direzione fissa, come in un planetario.
- 92 voci mono × matrice 92×64 → 64 uscite (~5,9k MAC/campione, SIMD).
- Voci naturalmente decorrelate → sorgenti estese percepite (es. catena = striscia).
- **Normalizzazione**: guadagno complessivo ∝ 1/√(celle attive), sempre attiva.
- Rotazione della sfera = rotazione del terreno rispetto alla griglia fissa (cambia cosa suona in ciascuna direzione).

### 9.1 Slope tra celle (strumento di editing morfologico)
- Agisce sulla **morfologia del terreno** al confine tra celle selezionate; valore selezionabile in [0, 1].
- **0 = canyon**: al confine il terreno scende a 0 → gradino percepibile e silenzio tra le celle.
- **1 = interpolazione** da centro a centro di tutti i parametri morfologici (altezza, pendenza, rugosità, picchi) → transizione continua.
- Implementazione proposta: nella fascia di confine, h = s·h_interp + (1−s)·h_canyon, con h_interp = fusione pesata (smoothstep sulla distanza geodetica dai due centri) e h_canyon = profilo che scende a 0 sul bordo.
- Applicato come evento atomico (come i gesti, §3.1).

## 10. UI (DPF, OpenGL/NanoVG)
### 10.0 Fase 1 (implementata, UIGeoSynth.cpp): sola visualizzazione + controlli
- Finestra ridimensionabile (default 1500×1000, minimo 900×600, proporzioni 3:2 bloccate): il disegno è fatto su 1200×800 e scalato. In alto, affiancati: **Pianeta** (600×560) e **Cella/Regione** (600×560). In basso: schede **G · L · T · W · P** con cursori (4 colonne × 6 righe; doppio click = default, shift = fine, rotella = passo).
- **Pianeta**: globo esterno ortografico (trascina = ruota, click = seleziona), 92 poligoni colorati per tipo, luminosità = energia live della cella, punto scuro = cella impulsiva, contorno della regione selezionata, raffiche del vento come cerchi, etichette F/B/L/R/U/D dell'ascoltatore. Tasto **Vista: mappa** = planetario srotolato az/el (F al centro, sinistra a sinistra), a punti.
- **Cella**: proiezione gnomonica dei campioni del terreno (punti colorati per tipo, luce = altezza), celle vicine sbiadite, anello della wavetable (Ring Radius), descrittori (tipo, tile, picco, volume, rugosità, picchi, parziali, eccitatore, regione, energia), spettro delle parziali (rapporto 1…64, log). **Regione**: tutte le celle della regione, medie e spettro fuso (energia media, 24 bin/ottava).
- Dati: istantanea del terreno pubblicata dal worker (triple buffer `UiSnap`), energia per cella e raffiche dall'audio (atomici, senza lock). Accesso diretto al motore (DISTRHO_PLUGIN_WANT_DIRECT_ACCESS).
- Grafica vettoriale: i punti sono raggruppati per colore (5 tipi × 12 toni) → pochi fill per frame.
- Fase 2: editing (pennelli, override per regione e per cella nello stato), vista interna, icona della testa.
- Sfera navigabile 3D con pennelli, focus, selezioni attive visualizzate.
### 10.1 Convenzione di orientamento (decisione documentata)
- **Sistema di riferimento = ascoltatore** (convenzione AmbiX): x = davanti, y = sinistra, z = alto; azimuth positivo verso **sinistra** (antiorario visto dall'alto), elevazione positiva verso l'alto.
- Il lato destro della sfera proietta **dalla destra** verso l'ascoltatore: una cella a az −90° si sente a destra. L'audio non viene mai specchiato.
- La specchiatura riguarda solo la grafica: guardando la sfera da fuori, di fronte alla cella 0, la destra dell'ascoltatore appare a sinistra dello schermo. Soluzione:
  - **Vista interna** (default per l'ascolto): camera al centro, rivolta verso la cella 0. Corrisponde esattamente a ciò che sente l'ascoltatore.
  - **Vista esterna** (per scolpire): camera orbitale libera, con etichette **F / B / L / R / U / D** sempre riferite all'ascoltatore e un'icona "testa" che ne mostra l'orientamento.
  - Un tasto passa da una vista all'altra; pennelli e selezioni funzionano in entrambe.
- **Zoom cella** (doppio click):
  - proiezione gnomonica sul piano tangente;
  - heightmap/isoipse, picchi marcati;
  - anelli concentrici con mappatura radiale del pitch;
  - pannello descrittori live;
  - pennelli fini; celle vicine sbiadite ai bordi;
  - frecce per passare alle celle adiacenti.

### 10.1 Fase 2a: override per cella e regione, mute e solo (implementata)
- Nel pannello Cella/Regione, sotto i descrittori: **Morphology, Bow, Body** (offset −1…+1 sommati al globale, poi limitati a 0…1), **Decay** (Pulse Decay × 2^(±2)), **Eccitatore** (globale / continuo / impulsivo), **Mute**, **Solo**, **Reset**. Doppio click su un cursore = 0.
- Vista Cella → si modifica la cella scelta; vista Regione → tutte le celle della regione (i valori restano sulle celle: le celle non si muovono, quindi gli override sopravvivono all'evoluzione).
- **Solo**: se almeno una cella è in solo suonano solo quelle; **Mute** la spegne. Valgono per terreno e vento, dopo la modalità d'ascolto.
- Globo e mappa: cella muta velata, solo con bordo giallo, timbro modificato con un anellino bianco.
- Salvataggio: stato DPF "cells" (testo `c:morph:bow:body:decay:exc:mute:solo;`, solo celle non di default), scritto dalla GUI e salvato con il progetto. Morphology ed eccitatore passano dal terreno (ricalcolo), Bow/Body/Decay/mute/solo agiscono subito nel motore.
- Fase 2b (in sospeso): pennelli sul terreno.

## 11. Architettura thread
- **Worker**: terreno, simulazione, descrittori, wavetable → double buffer lock-free.
- **Audio**: gesti, 92 voci, encoding, interpolazione parametri (anti-zipper).
- **UI**: rendering ed editing.

## 12. Roadmap MVP
1. Griglia + terreno statico + volume/tilt + encoding; test in Reaper con decoder binaurale (es. IEM).
2. Wavetable da orbita, picchi → parziali, rugosità; MIDI ch1/ch2 + modalità base (Single, Cluster, Pianeta).
3. Editing UI + zoom cella; modalità avanzate.
4. Evoluzione (tettonica/erosione/drift) + riproducibilità Project/Live/Bake.
5. Accordature (Scala, MTS-ESP).

## 13. Configurazione DPF (da HyperVerbAmbi, 7OA funzionante)
- `DISTRHO_PLUGIN_NUM_OUTPUTS 64`, `DISTRHO_PLUGIN_IS_SYNTH 1`, `DISTRHO_PLUGIN_WANT_MIDI_INPUT 1`.
- Input: 0 (solo sintesi).
- `DISTRHO_UI_USE_NANOVG 1`, `DISTRHO_PLUGIN_IS_RT_SAFE 1`, `-std=c++17 -fno-fast-math` (determinismo, §3.3).
- Target: vst3 + clap.

## 14. Punti aperti
- Leggere James (2014, 2015): lavoro più vicino (wave terrain → timbre spatialisation). Vedi BIBLIOGRAFIA.md.
- (nessuno al momento)
