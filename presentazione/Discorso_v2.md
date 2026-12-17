# Discorso – SpectralMangler e HyperVerb (v2)

*I titoli in grassetto servono solo come riferimento per le slide: non vanno letti. Circa 1250 parole, 9–10 minuti.*

---

**Apertura**

Buongiorno e grazie per essere qui. Mi chiamo Mattia Gabbriellini e oggi vi presento una piccola suite di plugin pensata per l'High Order Ambisonics al settimo ordine: SpectralMangler e HyperVerb.

**Il problema**

L'ambisonics permette di collocare le sorgenti sonore in uno spazio tridimensionale, e più alto è l'ordine, più precisa è la loro localizzazione: al settimo ordine si lavora con 64 canali.
Oggi però, nella composizione e nel live electronics, il flusso di lavoro è quasi sempre lo stesso: si elabora il suono in stereo, e solo alla fine si decide dove collocarlo. Lo spazio arriva dopo il suono. In un contesto live questo vuol dire tracce parallele, catene di filtri, encoder e routing complessi.
L'idea di questa suite è opposta: considerare la spazializzazione come parte integrante del processing. Non elaboro un suono e poi lo sposto: lo elaboro direttamente nello spazio.

**Il bin come oggetto**

Per farlo bisogna scendere a una scala più piccola del suono intero. La trasformata di Fourier a tempo breve, la STFT, divide il segnale in finestre, e ogni finestra in circa mille bin: mille piccole bande di frequenza, ognuna con una sua ampiezza e una sua fase. Lo spettrogramma non è altro che queste finestre messe una accanto all'altra.
SpectralMangler parte da un principio semplice: trattare ogni bin come un oggetto a sé stante, che si può congelare, spostare, cancellare, ripetere, deformare, e infine collocare in un punto dello spazio.

**Gli eventi**

Chi decide quali bin trattare, e quando? Il caso, ma un caso controllato.
A ogni finestra, un generatore di eventi stabilisce quanti eventi nascono secondo una distribuzione di Poisson: la stessa che descrive le gocce di pioggia su un tetto. In media ne cadono quante ne dice la densità, ma non si sa mai esattamente quando arriva la prossima.
Ogni evento sceglie una banda di frequenze, una durata e un tempo di dissolvenza, ognuno estratto all'interno di un intervallo minimo–massimo deciso dall'utente. La dissolvenza fa da crossfade tra suono originale e suono processato: niente click, e la possibilità di dosare quanto il processing si sente.
Questi eventi alimentano cinque effetti, che lavorano in cascata.

**Glitch**

Glitch congela una banda di bin. Nel momento in cui un evento la cattura, l'ampiezza di quei bin viene fissata e mantenuta nelle finestre successive.
Se però congelasse anche la fase, otterrebbe un ronzio metallico: un suono fermo non ha una fase ferma, ha una fase che gira. Per questo, al momento della cattura, stima la frequenza istantanea di ogni bin, come in un phase vocoder, e da lì in avanti la fase continua a ruotare a quella velocità.
Il risultato è un'istantanea dello spettro che resta viva, e che poi si dissolve di nuovo nel suono in ingresso.

**Blender**

Blender agisce sull'asse verticale, quello delle frequenze. Dentro un evento, ogni bin legge il contenuto di un altro bin vicino, scelto a caso entro una certa distanza.
Non è un pitch shift, perché ogni bin si sposta per conto suo: alcune parziali si scambiano di posto, altre si duplicano, altre non vengono più lette. Il timbro si sgrana, ma l'energia resta più o meno dov'era.

**Poisson**

Poisson è il più semplice, e forse il più efficace: dentro ogni evento i bin vengono silenziati.
Gli eventi arrivano come le gocce di prima, quindi nello spettro si aprono e si chiudono buchi, come una nuvola. Con una densità bassa si sentono piccole cadute; alzandola, il suono viene eroso finché ne restano solo frammenti.

**Repeat**

Repeat ha una memoria: conserva l'ultimo secondo e mezzo di spettro. Quando parte un evento, una banda di bin torna indietro nel tempo e manda in loop un frammento di quella memoria, con la propria velocità di lettura.
Bande diverse ripetono frammenti di lunghezze e velocità diverse: lo spettro balbetta in punti diversi, con ritmi diversi.

**Transform**

Transform è meno amorevole dei suoi fratelli, e agisce in modo più violento sia sull'ampiezza che sulla fase.
Sull'ampiezza può invertire l'energia, così che i picchi diventano valli, applicare guadagni casuali o il valore reciproco. Può pixelare lo spettro, facendo la media di blocchi di bin: una specie di bitcrusher spettrale. E può manipolare la fase, dal robotico al sussurrato.

**Lo spazio**

Ed ecco il punto centrale. Ogni bin processato riceve una propria direzione, estratta a caso in un intervallo di azimut ed elevazione, e viene codificato in ambisonics fino al settimo ordine.
Due parametri decidono come appare: la dimensione, che lo rende un punto preciso o una macchia più ampia, e la diffusione, che lo trasforma in una nuvola. I bin non processati restano dove si trova il suono originale.
L'effetto quindi non è un suono spostato altrove: è il suono che si frantuma nello spazio. Immaginate un Lego che cade a terra: alcuni pezzi si staccano e schizzano via, ognuno in una direzione diversa, mentre il resto rimane intero. La differenza è che qui i pezzi sono bin, volano solo nella zona di spazio che abbiamo scelto e, finito l'evento, tornano al loro posto.

**Reverb4D**

Passiamo a HyperVerb, che nasce dall'unione di due plugin: Reverb4D ed Exploder.
Reverb4D è un riverbero a feedback delay network: sedici linee di ritardo che si rimandano il suono a vicenda. La particolarità è che ogni linea corrisponde a un vertice di una figura a quattro dimensioni, un politopo: un ipercubo, un 24-cell, un toro di Clifford, e altri nei preset. Le distanze sulla figura stabiliscono la lunghezza delle linee: cambiare figura significa cambiare il carattere della stanza.

**La quarta dimensione**

Ma cosa vuol dire, per l'ascolto, una quarta dimensione?
Prendiamo una sfera e facciamole attraversare un piano. Chi vive nel piano prima non vede nulla, poi un punto, poi un cerchio che si allarga, si restringe e scompare.
Ora saliamo di una dimensione: un oggetto a quattro dimensioni che attraversa il nostro spazio tridimensionale. In Reverb4D la quarta dimensione, W, è la dimensione del silenzio: le linee di ritardo che si trovano oltre una certa soglia su W non si sentono.
Quando la figura ruota, i suoi vertici entrano ed escono dalla nostra fetta di spazio, e le code del riverbero scompaiono e ricompaiono in punti diversi, senza toccare la lunghezza delle linee. La stanza respira.

**Exploder**

Exploder parte da un'altra domanda: un suono si può scomporre in parti che si comportano diversamente nello spazio?
Lo spectral split separa l'ingresso in quattro componenti: armoniche, transienti, rumore e formanti. Nello spettrogramma le armoniche sono linee orizzontali, stabili nel tempo; i transienti sono linee verticali, brevi e larghe in frequenza; ciò che resta è rumore. Le formanti sono le zone dell'inviluppo che risaltano, quelle che danno a una voce le sue vocali.
Le quattro parti sommano sempre al suono originale: con i livelli a uno, rimettendole insieme si riottiene esattamente l'ingresso. Alzando o abbassando i livelli, invece, si riequilibra la fonte.
Ogni componente viaggia poi lungo un vettore, dal centro verso una direzione scelta. Vicino al centro è quasi omnidirezionale, avvolgente; allontanandosi diventa sempre più puntiforme. Si può letteralmente esplodere un suono nelle sue parti.
E se non si lavora in HOA, la modalità diretta manda le quattro componenti sui canali da uno a quattro, una per altoparlante.

**HyperVerb**

HyperVerb unisce le due idee. Le sedici linee del riverbero vengono divise in quattro gruppi, uno per componente, e ogni gruppo viene spostato nello spazio a quattro dimensioni in una direzione diversa: le armoniche davanti, lontane dal silenzio; il rumore spinto verso l'asse del silenzio.
Facendo ruotare la figura, ogni componente ha il suo riverbero, che sparisce da una zona per ricomparire in un'altra.

**Latenza**

Un'ultima nota tecnica è importante per il live. Una STFT con finestre da 2048 campioni introduce circa 43 millisecondi di latenza.
Per ridurla sono state usate finestre asimmetriche: la finestra di analisi resta lunga, così la risoluzione in frequenza non cambia, ma scende rapidamente alla fine; quella di sintesi è molto corta. La latenza scende fino a circa 5 millisecondi.
Nella separazione in componenti, invece, ogni maschera diventa un filtro che lavora direttamente nel tempo, e poiché le maschere sommano a uno la ricostruzione resta esatta, sempre con circa 5 millisecondi di latenza.
I plugin sono disponibili in VST3 e CLAP, per macOS, Windows e Linux.

**Chiusura**

Grazie per l'attenzione. Il QR code porta al progetto, e qui sotto trovate i miei contatti.
