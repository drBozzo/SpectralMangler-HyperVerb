# GeoSynth — Bibliografia tecnica

Per ogni voce: riferimento, DOI (o identificativo), cosa serve a GeoSynth, formule/algoritmi utili.
DOI marcati **(non verificato)** vanno controllati prima di citarli.

---

## A. Ambisonico: formato, encoding, rotazione

### A1. Nachbar, Zotter, Deleflie, Sontacchi (2011) — *AmbiX – A Suggested Ambisonics Format*
Ambisonics Symposium 2011, Lexington (KY). Nessun DOI.
**Uso:** convenzione di uscita (ACN + SN3D, nessuna fase di Condon–Shortley).
**Formule:**
- ACN = n(n+1) + m, con −n ≤ m ≤ n; canali = (N+1)² = 64 per N = 7.
- SH reali SN3D (θ = elevazione, φ = azimuth):
  Yₙᵐ(φ,θ) = Nₙ^|m| · Pₙ^|m|(sin θ) · { cos(mφ) se m ≥ 0 ; sin(|m|φ) se m < 0 }
  Nₙ^|m| = √[ (2 − δ₀ₘ) · (n−|m|)! / (n+|m|)! ]
- N3D = SN3D · √(2n+1).
- Encoding sorgente puntiforme: bₐ꜀ₙ(t) = s(t) · Yₐ꜀ₙ(φ,θ). Per GeoSynth: **b = E · s**, con E (64×92) precalcolata dai centri delle celle.

### A2. Zotter, Frank (2019) — *Ambisonics: A Practical 3D Audio Theory for Recording, Studio Production, Sound Reinforcement, and Virtual Reality*
Springer Topics in Signal Processing 19. DOI: 10.1007/978-3-030-17207-7 (open access).
**Uso:** riferimento generale (SH, encoding, max-rE, AllRAD, widening, rotazioni).
**Formule:**
- Pesi max-rE (approssimazione 3D): aₙ = Pₙ( cos(137,9° / (N + 1,51)) ). Per N = 7 → angolo ≈ 16,2°. Opzionale in uscita per ridurre i lobi laterali delle celle.
- Risoluzione angolare ~ larghezza lobo principale ∝ 1/(N+1).

### A3. Zotter, Frank (2012) — *All-Round Ambisonic Panning and Decoding*
J. Audio Eng. Soc. 60(10):807–820. AES e-lib 16554 (open access).
**Uso:** decodifica di monitoraggio (test fase 1) e concetto di "spread" energetico (vettore rE).

### A4. Rafaely (2015) — *Fundamentals of Spherical Array Processing*
Springer, STSP 8. DOI: 10.1007/978-3-662-45664-4.
**Uso:** trasformata di Fourier sferica e campionamento della sfera. Serve per espandere il terreno in SH (separazione l ≤ 7 = spazio, l > 7 = timbro).
**Formule:**
- f_nm = ∫ f(Ω) Yₙᵐ(Ω) dΩ ≈ Σᵢ wᵢ f(Ωᵢ) Yₙᵐ(Ωᵢ), con pesi di quadratura wᵢ (aree di Voronoi della mesh).
- La quadratura è esatta fino all'ordine N se i punti formano un t-design con t ≥ 2N (vedi B2).

### A5. Ivanic, Ruedenberg (1996) — *Rotation Matrices for Real Spherical Harmonics. Direct Determination by Recursion*
J. Phys. Chem. 100(15):6342–6347. DOI: 10.1021/jp953350u. (Esiste un erratum del 1998.)
**Uso:** rotazione dell'uscita ambisonica (Wigner-D per SH reali) a partire dalla sola matrice 3×3. Costo: blocco diagonale (2n+1)×(2n+1) per ogni ordine.

### A6. Choi, Ivanic, Gordon, Ruedenberg (1999) — *Rapid and stable determination of rotation matrices between spherical harmonics by direct recursion*
J. Chem. Phys. 111(19). DOI: 10.1063/1.480229.
**Uso:** versione numericamente più stabile della A5.

---

## B. Griglia sferica

### B1. Goldberg (1937) — *A Class of Multi-Symmetric Polyhedra*
Tôhoku Math. J. 43:104–108 (J-STAGE, accesso libero).
**Uso:** griglia a esagoni + 12 pentagoni.
**Formule:**
- GP(h,k): T = h² + hk + k²; numero di facce = 10T + 2 (12 pentagoni + 10(T−1) esagoni).
- GP(3,0): T = 9 → **92 celle**. Costruzione: duale della geodesica icosaedrica con frequenza 3.
- Raggio equivalente della cella: cos α = 1 − 2/N → per N = 92, α ≈ 12°, diametro ≈ 24°.

### B2. Hardin, Sloane (1996) — *McLaren's Improved Snub Cube and Other New Spherical Designs in Three Dimensions*
Discrete Comput. Geom. 15:429–441. DOI: 10.1007/BF02711518.
**Uso:** criteri di campionamento. **Nota correttiva:** 92 centri di Goldberg non formano un 14-design, quindi non bastano come quadratura per la SH-transform di ordine 7. Per l'**encoding** delle celle questo non conta; per la **SH-transform del terreno** si usa la mesh fine (~40k vertici) con pesi d'area.

### B3. Górski et al. (2005) — *HEALPix: A Framework for High-Resolution Discretization and Fast Analysis of Data Distributed on the Sphere*
Astrophys. J. 622:759–771. DOI: 10.1086/427976.
**Uso:** alternativa a celle di area uguale (quadrilateri) con SH-transform veloce. Utile se la mesh di Goldberg crea problemi di analisi.

### B4. Snyder (1987) — *Map Projections: A Working Manual*
USGS Professional Paper 1395. DOI: 10.3133/pp1395.
**Uso:** proiezione gnomonica per lo zoom della cella (le geodetiche diventano rette).
**Formule (in forma vettoriale, centro c, punto p unitari):**
- p_proj = p / (p·c) − c, con base tangente (e₁, e₂) ⟂ c → coordinate (x, y) = (p_proj·e₁, p_proj·e₂).
- Distanza geodetica: d = arccos(p·c).

---

## C. Generazione del terreno

### C1. Perlin (1985) — *An Image Synthesizer*
Computer Graphics (SIGGRAPH '85) 19(3):287–296. DOI: 10.1145/325165.325247.
### C2. Perlin (2002) — *Improving Noise*
ACM Trans. Graph. 21(3):681–682. DOI: 10.1145/566654.566636.
**Uso:** noise 3D campionato sulla sfera (nessuna cucitura, nessuna distorsione ai poli).
**Formule:** interpolante quintica 6t⁵ − 15t⁴ + 10t³ (continuità C²).

### C3. Ebert, Musgrave, Peachey, Perlin, Worley (2003) — *Texturing and Modeling: A Procedural Approach*, 3ª ed.
Morgan Kaufmann. ISBN 978-1-55860-848-1 (DOI non indicato).
**Uso:** fBm, hybrid multifractal, **ridged multifractal** (catene montuose).
**Formule:**
- fBm: f(p) = Σᵢ λ^(−iH) · noise(λⁱ p) (lacunarità λ ≈ 2, esponente di Hurst H).
- Ridged: sᵢ = (offset − |noise(λⁱ p)|)², pesato da wᵢ = clamp(sᵢ₋₁ · gain), f = Σ sᵢ · wᵢ · λ^(−iH).

### C4. Worley (1996) — *A Cellular Texture Basis Function*
SIGGRAPH '96, pp. 291–294. DOI: 10.1145/237170.237267.
**Uso:** crateri e bacini; base per le placche (Voronoi).
**Formule:** Fₙ(p) = distanza dall'n-esimo seme più vicino; combinazioni come F₂ − F₁ (creste ai bordi delle celle).

### C5. Musgrave, Kolb, Mace (1989) — *The Synthesis and Rendering of Eroded Fractal Terrains*
Computer Graphics (SIGGRAPH '89) 23(3):41–50. DOI: 10.1145/74334.74337.
**Uso:** erosione termica (economica, continua) e un primo modello idraulico.
**Algoritmo termico:** per ogni vicino j con Δh = hᵢ − hⱼ > T (angolo di talus), sposta c·(Δh − T) da i a j.

### C6. Mei, Decaudin, Hu (2007) — *Fast Hydraulic Erosion Simulation and Visualization on GPU*
Pacific Graphics 2007, pp. 47–56. DOI: 10.1109/PG.2007.15.
**Uso:** erosione idraulica con il modello a "virtual pipes" (adattabile al grafo della mesh).
**Formule:**
- flusso: fᵢⱼ ← max(0, fᵢⱼ + Δt·A·g·Δhᵢⱼ / l);
- capacità di trasporto: C = K_c · sin(α) · |v|;
- se C > s erodi K_s(C − s), altrimenti deposita K_d(s − C); trasporto ed evaporazione.

### C7. Cortial, Peytavie, Galin, Guérin (2019) — *Procedural Tectonic Planets*
Computer Graphics Forum 38(2). DOI: 10.1111/cgf.13614.
**Uso:** **riferimento principale per la tettonica su sfera**: placche che si muovono, subduzione, collisione, rift, controllo interattivo.
**Algoritmo di base:** placca k ruota attorno al polo di Eulero aₖ: p' = R(aₖ, ωₖ·Δt)·p; sollevamento sui fronti convergenti; rifting come evento.

### C8. Peytavie, Cortial, Galin, Guérin (2020) — *Real-time hyper-amplification of planets*
The Visual Computer. DOI: 10.1007/s00371-020-01923-4.
**Uso:** aggiungere dettaglio (l > 7, cioè timbro) a un pianeta tettonico a bassa risoluzione.

### C9. Cordonnier et al. (2016) — *Large Scale Terrain Generation from Tectonic Uplift and Fluvial Erosion*
Computer Graphics Forum 35(2) (Eurographics 2016). DOI: 10.1111/cgf.12820 **(non verificato)**.
**Uso:** equilibrio tra sollevamento ed erosione con la stream power law: ∂h/∂t = u − k·Aᵐ·sⁿ (A = area drenata, s = pendenza). Utile per un'evoluzione "stabile" che non si appiattisce.

### C10. Génevaux et al. (2013) — *Terrain Generation Using Procedural Models Based on Hydrology*
ACM Trans. Graph. 32(4), art. 143. DOI: 10.1145/2461912.2461996.
**Uso:** catene e valli generate da reti idrografiche (creste "dendritiche").

### C11. Galin et al. (2019) — *A Review of Digital Terrain Modeling*
Computer Graphics Forum 38(2):553–577. DOI: 10.1111/cgf.13657.
**Uso:** rassegna di riferimento (procedurale, simulazione, example-based); utile per scegliere gli algoritmi.

---

## D. Analisi morfologica (descrittori)

### D1. Meyer, Desbrun, Schröder, Barr (2003) — *Discrete Differential-Geometry Operators for Triangulated 2-Manifolds*
In: Visualization and Mathematics III, Springer. DOI: 10.1007/978-3-662-05105-4_2.
**Uso:** gradiente, curvatura e laplaciano sulla mesh sferica (acutezza delle vette → Q).
**Formula (cotangente):** Δfᵢ = 1/(2Aᵢ) · Σⱼ (cot αᵢⱼ + cot βᵢⱼ)(fⱼ − fᵢ), con Aᵢ = area di Voronoi del vertice.

### D2. Kirmse, de Ferranti (2017) — *Calculating the prominence and isolation of every mountain in the world*
Progress in Physical Geography 41(6):788–802. DOI: 10.1177/0309133317738163.
**Uso:** filtrare i picchi rilevanti (evita che il rumore generi centinaia di parziali).
**Definizioni:**
- prominenza = h_picco − h_sella chiave (la sella più alta verso terreno più alto);
- isolamento = distanza dal punto più vicino più alto.
Soglia di prominenza = parametro "numero di parziali".

### D3. Vincent, Soille (1991) — *Watersheds in Digital Spaces: An Efficient Algorithm Based on Immersion Simulations*
IEEE TPAMI 13(6):583–598. DOI: 10.1109/34.87344.
### D4. Barnes, Lehman, Mulla (2014) — *Priority-Flood: An Optimal Depression-Filling and Watershed-Labeling Algorithm for Digital Elevation Models*
Computers & Geosciences 62:117–127. DOI: 10.1016/j.cageo.2013.04.024.
**Uso:** modalità MIDI **Bacino** (etichettatura degli spartiacque) e calcolo delle selle per la prominenza. Priority-Flood funziona su mesh arbitrarie, O(n log n) in floating point.

### D5. Bigün, Granlund (1987) — *Optimal Orientation Detection of Linear Symmetry*
Proc. 1st ICCV, London, pp. 433–438.
**Uso:** anisotropia e direzione delle creste (structure tensor).
**Formule:** J = G_σ ∗ (∇h ∇hᵀ); autovalori λ₁ ≥ λ₂; anisotropia = (λ₁ − λ₂)/(λ₁ + λ₂); direzione della cresta = autovettore di λ₂.

### Rugosità (definizione operativa, nessun paper specifico)
r = RMS(h − smooth(h)) sulla cella, oppure la potenza nelle bande SH l > 7 ristretta alla cella.

---

## E. Sintesi da superfici / immagini

### E1. Mitsuhashi (1982) — *Audio Signal Synthesis by Functions of Two Variables*
J. Audio Eng. Soc. 30(10):701–706. AES e-lib 3815 (nessun DOI).
**Uso:** fondamento della wave terrain synthesis.
**Formula:** y(t) = f(x(t), y(t)) letta lungo un'orbita. In GeoSynth l'orbita è un anello geodetico di raggio r attorno al centro c della cella (periodica per costruzione): p(t) = cos(r)·c + sin(r)·(cos ωt·e₁ + sin ωt·e₂).

### E2. Borgonovo, Haus (1984) — *Musical Sound Synthesis by Means of Two-Variable Functions: Experimental Criteria and Results*
Proc. ICMC 1984, Paris. Nessun DOI.
**Uso:** criteri sulla scelta delle superfici e delle orbite (continuità, aliasing).

### E3. Verplank, Mathews, Shaw (2000) — *Scanned Synthesis*
Proc. ICMC 2000, Berlin. hdl: 2027/spo.bbp2372.2000.235.
**Uso:** wavetable dinamica letta da un sistema fisico lento (< 15 Hz). Analogo diretto del terreno che evolve (tettonica / erosione) mentre lo si legge.

### E4. James (2015) — *Spectromorphology and Spatiomorphology: Wave Terrain Synthesis as a Framework for Controlling Timbre Spatialisation in the Frequency Domain*
Tesi di dottorato, Edith Cowan University. ro.ecu.edu.au/theses_ebooks/4.
### E5. James (2014) — *Sound Shapes and Spatial Texture: Frequency-Space Morphology*
Proc. ICMC–SMC 2014, pp. 1437–1443.
**Uso:** **il lavoro più vicino a GeoSynth**. Wave terrain come controllo della distribuzione spaziale dello spettro (timbre spatialisation). Da leggere per primo, per la mappatura e per distinguere il contributo originale.

### E6. Yeo, Berger (2006) — *Application of Raster Scanning Method to Image Sonification, Sound Visualization, Sound Analysis and Synthesis*
Proc. DAFx-06, Montréal. Nessun DOI.
### E7. Yeo, Berger (2005) — *A Framework for Designing Image Sonification Methods*
Proc. ICAD 2005, Limerick.
**Uso:** distinzione tra *scanning* (percorso fisso → wavetable) e *probing* (puntatore controllato → MIDI focus). Inquadra le due modalità di lettura delle celle.

---

## F. Sorgenti estese e decorrelazione

### F1. Potard, Burnett (2004) — *Decorrelation Techniques for the Rendering of Apparent Sound Source Width in 3D Audio Displays*
Proc. DAFx-04, Napoli. Nessun DOI.
**Uso:** l'ampiezza percepita cresce al diminuire dell'IACC. Giustifica la scelta di 92 voci decorrelate e la catena montuosa percepita come "striscia".

### F2. Zotter, Frank (2013) — *Efficient Phantom Source Widening*
Archives of Acoustics 38(1):27–37. DOI: 10.2478/aoa-2013-0004.
### F3. Zotter, Frank, Kronlachner, Choi (2014) — *Efficient Phantom Source Widening and Diffuseness in Ambisonics*
EAA Joint Symposium on Auralization and Ambisonics, Berlin. DOI: 10.14279/depositonce-12.
**Uso:** widening in ambisonico con filtri sparsi a basso costo. Utile per allargare una singola cella (modalità Single) senza duplicare voci.

### F4. Pihlajamäki, Santala, Pulkki (2014) — *Synthesis of Spatially Extended Virtual Sources with Time-Frequency Decomposition of Mono Signals*
J. Audio Eng. Soc. 62(7/8):467–484. DOI non verificato (AES e-lib 17339).
**Uso:** distribuzione casuale dei bin tempo-frequenza su più direzioni. Alternativa per lo strato "texture" e per il sidechain. Attenzione: altera il timbro e dà artefatti sui transienti.

---

## G. Riproducibilità / PRNG

### G1. Salmon, Moraes, Dror, Shaw (2011) — *Parallel Random Numbers: As Easy as 1, 2, 3*
Proc. SC '11. DOI: 10.1145/2063384.2063405.
**Uso:** PRNG counter-based (Philox / Threefry).
**Schema:** x = Philox(counter = (passo, cella, indice), key = seed). Accesso casuale O(1) a qualsiasi passo, quindi seek e checkpoint deterministici.

### G2. O'Neill (2014) — *PCG: A Family of Simple Fast Space-Efficient Statistically Good Algorithms for Random Number Generation*
Harvey Mudd College, Tech. Report HMC-CS-2014-0905.
**Uso:** alternativa più semplice con jump-ahead; per l'accesso casuale per (passo, cella) è preferibile G1.

---

## J. Generazione procedurale a regole (strato "roguelike", SPEC §4.3)

### J1. Karth, Smith (2017) — *WaveFunctionCollapse is Constraint Solving in the Wild*
Proc. FDG '17 (12th Int. Conf. on the Foundations of Digital Games), art. 68. DOI: 10.1145/3102071.3110566.
**Uso:** fondamento del WFC come risoluzione di vincoli. GeoSynth ne usa una versione **morbida** sul grafo delle 92 celle: pesi per tipo invece di insiemi ammessi, quindi niente contraddizioni.
**Algoritmo:** si sceglie la cella a entropia minima H = −Σ p log p, si campiona il tipo dai pesi, si propagano i vincoli alle vicine (p_v[u] ← p_v[u]·W[t][u]), e si ripete.

### J2. Karth, Smith (2021) — *WaveFunctionCollapse: Content Generation via Constraint Solving and Machine Learning*
IEEE Transactions on Games. DOI: 10.1109/TG.2021.3076368.
**Uso:** versione estesa (vincoli appresi da esempi); utile se in futuro la matrice di adiacenza venisse appresa da mappe di esempio.

### J3. Johnson, Yannakakis, Togelius (2010) — *Cellular Automata for Real-Time Generation of Infinite Cave Levels*
Proc. PCG Workshop / FDG 2010. DOI: 10.1145/1814256.1814266 **(non verificato)**.
**Uso:** automi cellulari per mappe generate in tempo reale; alternativa o complemento al WFC (regole locali iterate → regioni coese). Utile per far evolvere le tile nel tempo.

### J4. Shaker, Togelius, Nelson (2016) — *Procedural Content Generation in Games*
Springer, Computational Synthesis and Creative Systems. DOI: 10.1007/978-3-319-42716-4.
**Uso:** manuale di riferimento (rumore e frattali per paesaggi, cap. 4; metodi costruttivi, cap. 3; grammatiche, vincoli).

---

## H. Accordature (riferimenti tecnici, non accademici)
- **Scala .scl / .kbm** — formato di Manuel Op de Coul, specifica sul sito Huygens-Fokker (huygens-fokker.org/scala/scl_format.html).
- **MTS-ESP** — ODDSound, libreria client open source (github.com/ODDSound/MTS-ESP).

---

## I. Fisica di supporto (risultati standard)
- Autovalori del laplaciano sulla sfera: Δ_S² Yₙᵐ = −n(n+1)·Yₙᵐ, degeneri in m (2n+1 modi). Base per un eventuale motore modale: fₙ ∝ √(n(n+1)); il terreno come perturbazione rompe la degenerazione.

## K. Vento: raffiche, trasporto, sintesi (per il modello a eventi, SPEC §5.2)
- **K1** Taylor, G. I. (1938). *The spectrum of turbulence.* Proc. R. Soc. A 164, 476–490. DOI 10.1098/rspa.1938.0032 (da verificare). Ipotesi della turbolenza "congelata": le strutture (raffiche) sono trasportate dal vento medio senza cambiare, ∂T/∂t = DT/Dt − U·∇T; valida se la fluttuazione < ½ del vento medio. → una raffica è un evento che **viaggia** di cella in cella con velocità U lungo una direzione.
- **K2** Hilland, R., Christen, A. (2024). *A Systematic Investigation of the Applicability of Taylor's Hypothesis in an Idealized Surface Layer.* Boundary-Layer Meteorology. DOI 10.1007/s10546-024-00861-1. Le strutture grandi viaggiano circa al vento medio, quelle piccole più lente → raffiche ampie veloci e coerenti, dettaglio fine locale.
- **K3** Raffica discreta "1 − cos" (FAR Part 25; IEC 61400-1 ECG/ECD): U(t) = (U_g/2)·(1 − cos(π t/T)), salita T ≈ 10 s nello standard eolico; IEC EOG a "cappello messicano". → inviluppo di nascita/estinzione di un evento (Hann), con un lieve calo prima e dopo (cappello messicano) per il "respiro".
- **K4** Hannesdóttir, Á., Verelst, D. R., Urbán, A. M. (2023). *Extreme coherent gusts with direction change – probabilistic model, yaw control, and wind turbine loads.* Wind Energ. Sci. 8, 231–245. DOI 10.5194/wes-8-231-2023. Modello probabilistico congiunto di tempo di salita, ampiezza e cambio di direzione → distribuzioni per i parametri casuali degli eventi.
- **K5** Kaimal, J. C., Wyngaard, J. C., Izumi, Y., Coté, O. R. (1972). *Spectral characteristics of surface-layer turbulence.* Q. J. R. Meteorol. Soc. 98, 563–589. DOI 10.1002/qj.49709841707 (da verificare). Spettro di Kaimal (IEC 61400-1): la turbolenza dipende da vento medio, rugosità z₀ e quota; pendenza −5/3 (Kolmogorov) alle alte frequenze → la rugosità della cella aumenta intensità e rapidità delle fluttuazioni.
- **K6** Selfridge, R., Moffat, D., Avital, E. J., Reiss, J. D. (2018). *Creating Real-Time Aeroacoustic Sound Effects Using Physically Informed Models.* J. Audio Eng. Soc. 66(7/8), 594–607. DOI 10.17743/jaes.2018.0033. Tono eolico per distacco di vortici (Strouhal St ≈ 0,2: f = St·U/d), sorgenti compatte con rumore sagomato → il centro spettrale del vento sale **∝ U** (velocità della raffica), non solo il volume.
- **K7** Curle, N. (1955). *The influence of solid boundaries upon aerodynamic sound.* Proc. R. Soc. A 231, 505–514. DOI 10.1098/rspa.1955.0191 (da verificare). Sorgente dipolare: potenza ∝ U⁶ → livello ≈ 60·log₁₀(U/U₀) dB: piccole variazioni di velocità danno grandi variazioni di volume (crescita "organica" della raffica).
- **K8** Farnell, A. (2010). *Designing Sound.* MIT Press. ISBN 978-0-262-01441-0. Capitolo sul vento: rumore filtrato da un passa-banda modulato da un'unica variabile lenta di velocità, più fischi e ululati su ostacoli → un solo parametro U(t) per evento pilota livello, centro e Q.

---

## L. Eccitazione continua di risonatori modali (droni, SPEC §5.3)
- **L1** Stilson, T., Smith, J. O. (1996). *Alias-Free Digital Synthesis of Classic Analog Waveforms.* Proc. ICMC 1996, Hong Kong. hdl 2027/spo.bbp2372.1996.101. Treno d'impulsi a banda limitata (BLIT), forma chiusa: y(n) = (M/P)·Sinc_M(M·n/P), con Sinc_M(x) = sin(πx)/(M·sin(πx/M)) e M = 2·⌊P/2⌋+1 armoniche (P = periodo in campioni). Spettro **piatto**: tutte le armoniche di f0 alla stessa ampiezza, fino a Nyquist, senza aliasing. → sorgente "intonata" che lascia ai risonatori il compito di dare le ampiezze delle parziali.
- **L2** van den Doel, K., Kry, P. G., Pai, D. K. (2001). *FoleyAutomatic: Physically-Based Sound Effects for Interactive Simulation and Animation.* Proc. SIGGRAPH 2001, 537–544. DOI 10.1145/383259.383322. Sintesi modale guidata da forze di contatto continue: lo **strisciamento** è il profilo della superficie letto alla velocità di contatto (più rumore di rugosità) e mandato nei modi; il rotolamento è un impulso filtrato. → l'archetto "striscia" sul profilo dell'anello della montagna: la rugosità del terreno diventa la grana dell'eccitazione.
- **L3** Cook, P. R. (1997). *Physically Informed Sonic Modeling (PhISM): Synthesis of Percussive Sounds.* Computer Music Journal 21(3). (DOI da verificare.) PhISEM: eventi stocastici (Poisson) che eccitano risonatori; la somma di molti eventi brevi è un rumore che decade. → l'eccitazione "strofinata" come flusso di micro-impulsi casuali, ponte tra il modo impulsivo (pochi colpi) e il rumore (infiniti colpi).
- **L4** Essl, G., Cook, P. R. (1999). *Banded Waveguides: Towards Physical Modeling of Bowed Bar Percussion Instruments.* Proc. ICMC 1999, Pechino, 321–324. hdl 2027/spo.bbp2372.1999.408. Essl, G., Serafin, S., Cook, P. R., Smith, J. O. (2004). *Theory of Banded Waveguides.* Computer Music Journal 28(1), 37–50. DOI 10.1162/014892604322970634. Strutture fortemente inarmoniche (barre, campane, bicchieri) eccitate con l'arco: ogni modo è una banda stretta con il suo ritardo; l'arco sostiene i modi inarmonici. → riferimento per l'evoluzione futura (risonatori + ritardo per modo, arco non lineare).
- **L5** Avanzini, F., Serafin, S., Rocchesso, D. (2005). *Interactive Simulation of Rigid Body Interaction With Friction-Induced Sound Generation.* IEEE Trans. Speech and Audio Processing 13(5), 1073–1081. (DOI da verificare.) Attrito fisico (modello elasto-plastico) accoppiato a risonatori modali: strofinio, frenata, porta che cigola. → riferimento per un arco non lineare (stick-slip), se l'arco stocastico non bastasse.

## M. Risonatore morfologico: modi propri della superficie (proposta, SPEC §5.4)
- **M1** Kac, M. (1966). *Can One Hear the Shape of a Drum?* American Mathematical Monthly 73(4, parte 2), 1–23. DOI 10.2307/2313748. Le frequenze di una membrana sono gli autovalori del Laplaciano sul dominio (Helmholtz ∇²u + λu = 0, u = 0 al bordo). Risposta (Gordon, Webb, Wolpert 1992): la forma non si ricava sempre dallo spettro, ma lo spettro dipende dalla forma. → i modi della cella come sua "firma".
- **M2** van den Doel, K., Pai, D. K. (1998). *The Sounds of Physical Shapes.* Presence 7(4), 382–395. DOI 10.1162/105474698565794. Dalla forma e dal materiale: (1) frequenze proprie, (2) ampiezze dei modi in funzione del punto di contatto, (3) decadimenti dall'attrito interno, (4) mappa dei suoni sulla geometria. → ampiezza del modo j = |u_j(punto di contatto)|: il punto dove "suoni" la montagna cambia il timbro.
- **M3** Adrien, J.-M. (1991). *The Missing Link: Modal Synthesis.* In De Poli, Piccialli, Roads (a cura di), *Representations of Musical Signals*, MIT Press, 269–298. Fondamento della sintesi modale: un oggetto = banco di oscillatori smorzati.
- **M4** Smorzamento di Rayleigh: D = αM + βK; il modo n decade con α/2 + β·ω_n²/2 (alte frequenze più brevi). Riferimento divulgativo: James, D. L., *Modal Sound Explorer* (demo online, ispirata a M2). → decadimenti dei modi da rugosità (β) e altezza (α).
- **M5** Lévy, B., Zhang, H. *Spectral Mesh Processing.* Corso SIGGRAPH (anno da verificare, 2009/2010). Laplaciano su mesh (grafo dei vicini) e suoi autovettori. → i ~220 campioni di una cella con i loro vicini sono già una mesh: K = Laplaciano pesato, M = masse dai campioni.
- **M6** Calcolo a runtime: *Level-of-Detail Modal Analysis for Real-time Sound Synthesis* (RWTH Aachen, graphics.rwth-aachen.de/publication/02115; autori, sede e anno da verificare): analisi modale a runtime con livelli di dettaglio per oggetti creati o modificati durante l'uso. → ricalcolo solo delle celle che cambiano, a bassa risoluzione.

## N. Sonorità percepita (bilanciamento terreno/vento, SPEC §0)
- **N1** Stevens, S. S. (1957). *On the Psychophysical Law.* Psychological Review 64(3), 153–181. DOI 10.1037/h0046162 (da verificare). Sonorità ∝ intensità^0,3 (≈ pressione^0,6): +10 dB ≈ sonorità ×2. → N = Σ(E_b)^0,3, guadagno = (N_ref/N)^(1/0,6).
- **N2** Zwicker, E., Fastl, H. *Psychoacoustics: Facts and Models* (3ª ed., Springer 2007). DOI 10.1007/978-3-540-68888-4 (da verificare). Sonorità specifica per banda critica con esponente ≈ 0,23 sopra soglia, sonorità totale = somma sulle bande: un rumore che occupa molte bande critiche suona molto più forte di un tono della stessa potenza. Standardizzato in ISO 532-1:2017.
- **N3** IEC 61672-1:2013, pesatura A (formula R_A(f) con poli 20,6 / 107,7 / 737,9 / 12194 Hz). ISO 226:2003/2023, curve isofoniche: a 60–80 phon la perdita dei bassi è circa metà di quella della curva A (che corrisponde a ~40 phon). → pesatura A dimezzata in dB.

## Ordine di lettura consigliato
1. E5, E4 (James): stato dell'arte più vicino.
2. A2 (Zotter & Frank): base ambisonica.
3. C7 (Cortial): tettonica su sfera.
4. D2 + D4: estrazione dei picchi e dei bacini.
5. F1, F2: percezione delle sorgenti estese.
