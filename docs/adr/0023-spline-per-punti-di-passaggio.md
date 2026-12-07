# ADR 0023: La spline per punti di passaggio come AutoCAD, e le curve unite in una spline

- **Stato:** Accettato
- **Data:** 2026-12-01
- **Corretto:** 2026-12-01 — decisioni della revisione del contratto
  (#333): nodi e punti di controllo costruiti oltre il dominio (#356), nodi
  che l'arrotondamento può far coincidere (#357), nodi di `joinToSpline`
  oltre il dominio (#360) e componenti delle tangenti (#364), ingressi fuori
  dall'uso reale; *Kink* alla cucitura di un fit chiuso (#358); curve chiuse
  rifiutate in `joinToSpline` (#359); numero minimo di span di un arco
  (#361); vertici di `toPolyline` posti in modo adattivo (#362). Dove il
  testo sotto dice altro vale `spline_fit.hpp`.
- **Corretto:** 2026-12-02 — revisione del piano della tappa 0.4 (#366): la
  spline di `joinToSpline` «aperta anche quando la catena si chiude» è aperta
  nella scrittura del DXF (non periodica, senza il segnale di chiusa), come
  in AutoCAD; per il kernel, con gli estremi uguali, è chiusa (`isClosed`),
  come VE dell'ADR 0019. Il punto 6 si legge così.
- **Corretto:** 2026-12-07 — pesi alle giunzioni di `joinToSpline` (#468):
  i pesi di ogni pezzo sono riscalati da un fattore positivo suo, che non
  cambia la curva: il primo pezzo comincia con peso 1, ogni altro con il peso
  finale del precedente; anche le linee e le spline non razionali ricevono il
  fattore. Il punto 6 si legge così.
- **Corretto:** 2026-12-07 — spline non agganciate in `joinToSpline` (#475):
  ogni spline della catena entra nella sua forma agganciata, la stessa curva
  sui nodi del suo intervallo utile con gli estremi ripetuti grado + 1 volte,
  senza i nodi esterni e i controlli inutilizzati; nodi interni e molteplicità
  restano. L'elevazione, i nodi spostati o specchiati e il riscalamento dei
  pesi di #468 valgono su questa forma; lo specchio è rispetto agli estremi
  dell'intervallo utile e il primo pezzo, se è una spline, comincia dal suo
  inizio utile. Il punto 6 si legge così.
- **Richiesta:** #326 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1079
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4, per Tecnigrafo 0.8.2 (scheda da scrivere all'apertura)

## Richiesta

Il comando `SPLINE` di Tecnigrafo con il metodo *Fit* deve dare la stessa curva
di AutoCAD per gli stessi punti e le stesse opzioni (le tre parametrizzazioni
dei nodi, le tangenti, *Close*), e rifarla quando i punti di passaggio cambiano
(`SPLINEDIT` *Fit data*, *Close*, *Open*, i grip). Con una tolleranza diversa da
0 basta una spline entro la tolleranza (decisione D3 del piano di Tecnigrafo).
Servono anche linee, archi e archi d'ellisse come spline, l'unione in una spline
(`JOIN` con una spline come sorgente, `SPLINEDIT` *Join*) con i dati di AutoCAD,
e la conversione in polilinea con la precisione di AutoCAD. Il testo completo è
nella issue #326; blocca PT14, PT15 e PT21 della 0.8.2 di Tecnigrafo.

## Valutazione

- **Spetta a solid-space:** l'interpolazione, l'approssimazione, l'unione e la
  conversione sono costruzioni geometriche del piano, compito di `geom2d`
  ([ADR 0008](0008-componente-geom2d.md)). L'ADR 0059 di Tecnigrafo, punti 5 e
  6, le affida qui e tiene per sé i comandi, i dati di passaggio nel DXF e i
  passi semplici sui dati (*Purge*, un peso, un punto di controllo spostato,
  *Reverse*).
- **Esiti 1 e 2 esclusi da un vincolo già preso:** `geom2d` compila senza OCCT
  ([ADR 0008](0008-componente-geom2d.md), punto 4; ADR 0030 di Tecnigrafo,
  punto 5; [ADR 0007](0007-tappe-su-richiesta.md), punto 8).
- **Esito 3**, in `geom2d`, con un'intestazione nuova, `spline_fit.hpp`, sopra
  `spline.hpp` ([ADR 0019](0019-spline-nel-piano.md)). Nessuna dipendenza nuova.
- **Perché deve essere proprio la curva di AutoCAD.** Rileggendo un DXF, AutoCAD
  rifà dai punti di passaggio, con i nodi *Chord*, ogni spline che li ha
  (`autocad-spline-sqrt` e la spline scalata di `autocad-break-lengthen`; D4 e
  D7 di Tecnigrafo). Una spline per passaggi scritta da Tecnigrafo resta uguale
  in AutoCAD solo se la nostra interpolazione è la sua.
- **Su che cosa si basa:** il testo della richiesta; l'ADR 0059 e il piano della
  0.8.2 di Tecnigrafo (da `main`, `34e8a1d`); l'interpolazione con le spline
  cubiche (C. de Boor, *A Practical Guide to Splines*, capitolo 4; L. Piegl,
  W. Tiller, *The NURBS Book*, capitolo 9), come documentazione e non come
  codice. **Prove eseguite** con uno script di prova fuori dal repository, che
  rifà le spline dei DXF di AutoCAD in `Matleyx78/dxf-test-file` dai loro punti
  di passaggio e le confronta con i punti di controllo del file:
  - **aperta, tolleranza 0:** l'interpolazione cubica con i nodi uguali ai
    parametri dei punti, agganciati agli estremi, e agli estremi la **derivata
    seconda nulla** (spline naturale): S1 di `autocad-spline-passaggi`, la
    spline di partenza di `autocad-splinedit`, quella di T2 di
    `autocad-curve-modifica`, entro 1e-13; K1 è uguale a S1;
  - ***Square root* e *Uniform*:** le stesse condizioni con i nodi radici delle
    distanze e 0, 1, 2…: K2 e K3 di `autocad-spline-a-mano`, entro 1e-13;
  - **tangenti date:** la derivata rispetto al parametro *Chord* è il versore
    salvato, l'altro estremo resta naturale: S2, S3 e S4, entro 1e-13 (derivate
    di norma 1);
  - **chiusa con la `SPLINE` nuova e con *Close* di `SPLINEDIT`:** la spline
    periodica, con le derivate prima e seconda uguali all'inizio e alla fine e
    il punto iniziale ripetuto in fondo, scritta agganciata: F2 di
    `autocad-spline-cv-a-mano` (AutoCAD LT 2026) entro 4e-13, F1 di
    `autocad-splinedit` entro 7e-14;
  - **chiusa con la `SPLINE` vecchia della console**, che salva una tangente:
    agganciata, con la tangente salvata come derivata ai due estremi: S6 e S7,
    entro 1e-13 (come AutoCAD scelga la tangente predefinita non serve: il DXF
    la porta);
  - **tolleranza diversa da 0:** S5 ha gli stessi 7 punti di controllo
    dell'interpolazione, comincia e finisce nei punti estremi, ma i nodi non
    sono le distanze fra i punti dati: il metodo di AutoCAD non si ricava
    (D3);
  - ***Kink*** (F9 di `autocad-splinedit`): i punti si dividono nel punto
    scelto, ogni parte è interpolata con le derivate agli estremi della spline
    di prima negli stessi parametri, e le parti si uniscono con il nodo ripetuto
    quattro volte e il punto di controllo ripetuto; entro 5e-7, il limite della
    derivata numerica della prova;
  - **unione** (J2–J4 di `autocad-curve-modifica`, J4 e J5 di
    `autocad-curve-modifica-2`, F3 di `autocad-splinedit`): una linea è un arco
    di Bézier cubico con i punti a un terzo e due terzi e un intervallo di
    parametro lungo 1; un arco d'ellisse è diviso in tratti uguali di al più un
    quarto di giro del parametro (180° in 2, 213° in 3), ciascuno l'arco
    razionale quadratico alzato al terzo grado, con i pesi
    (1 + 2 cos(d / 2)) / 3 (0,804738 per 90°, 0,876157 per 71°) e un intervallo
    lungo d; una spline tiene i suoi nodi, spostati; le giunzioni sono nodi
    ripetuti tre volte con un punto di controllo comune; il risultato è
    razionale, con i pesi 1, appena entra una curva che non è una spline, e non
    razionale fra due spline;
  - **polilinea** (F4 e F5 di `autocad-splinedit`, precisione 4 e 25): i
    vertici stanno sulla curva, ai nodi e a parametri che dimezzano
    l'intervallo utile (multipli di T / 128 e delle sue metà); le distanze
    massime fra curva e polilinea sono 0,171 e 0,0169, con la diagonale
    dell'ingombro di 66,6. Da due soli casi il criterio di AutoCAD non si
    ricava.
- **Non verificato:** le tangenti con i nodi *Square root* e *Uniform* (nessun
  file le ha: la scala è nostra, Decisione, punto 3); gli archi di cerchio e i
  tratti curvi di una polilinea nell'unione (per analogia con l'arco d'ellisse);
  l'unione di spline di gradi diversi; *Kink* su una spline chiusa o con una
  tolleranza; la polilinea di una spline chiusa. Nessun prototipo: i costi sono
  un obiettivo da misurare (Decisione, punto 9).

### I casi della richiesta

| Caso | Risposta del contratto |
|---|---|
| S1–S4, S6, S7 di `autocad-spline-passaggi`; K1–K3 di `autocad-spline-a-mano` | `fitSpline` dà i punti di controllo e i nodi di AutoCAD entro `kRelativeFitError` |
| S5 (tolleranza 0,85), S8 (chiusa, tolleranza 1,3, una tangente) | `fitSpline`: stessi nodi e stesso numero di punti di controllo dell'interpolazione, estremi nei punti dati, ogni altro punto entro la tolleranza; i punti di controllo possono differire da quelli di AutoCAD (D3) |
| F1 (*Close*), F2 (*Close* poi *Open*), F7, F8, F10, F12, F13 di `autocad-splinedit` | Tecnigrafo cambia i dati di passaggio e chiama `fitSpline` |
| F9 (*Kink*) | `kinkSpline` |
| F3 (*Join* con una linea); J2, J3, J4 di `autocad-curve-modifica`; J4, J5 di `autocad-curve-modifica-2` | `joinToSpline`: grado, pesi, nodi e numero dei punti di controllo di AutoCAD |
| F4, F5 (*Polyline*, precisione 4 e 25) | `toPolyline`: vertici sulla curva, ai nodi e sulla griglia che dimezza; il numero dei vertici di AutoCAD non è garantito |
| F2 di `autocad-spline-cv-a-mano` (*Fit*, *Close*) | `fitSpline` chiusa senza tangente: la spline periodica |
| F3, F4 di `autocad-spline-cv-a-mano` (*Square root*, *Uniform*) | `fitSpline` con quei nodi |

## Alternative considerate

- **Esito 1 o 2 (OCCT):** esclusi dall'ADR 0008, punto 4, e dall'ADR 0030 di
  Tecnigrafo, punto 5. `GeomAPI_Interpolate` di OCCT non dà comunque le
  condizioni agli estremi di AutoCAD.
- **Esito 4:** il bisogno spetta a solid-space (sopra).
- **L'interpolazione dei libri con i nodi mediati** (Piegl e Tiller, 9.2.1):
  dà un'altra curva, e AutoCAD la rifarebbe diversa rileggendo il file.
- **Imitare la tolleranza di AutoCAD:** il metodo non è pubblicato e S5 e S8 non
  bastano a ricavarlo; il responsabile ha già scelto la D3.
- **Un criterio della polilinea ricavato per tentativi:** due casi non lo
  determinano; la formula del contratto rifà le distanze massime di F4 e F5, e
  il numero dei vertici di AutoCAD resta un obiettivo (Decisione, punto 7).
- **Il controllo della contiguità nell'unione:** la regola delle tolleranze
  per decidere quali curve si toccano la applica già Tecnigrafo per `JOIN`
  (REGOLE-NUMERICHE.md, sezione 4); qui, come in `joinAligned`, la catena
  arriva decisa.

## Decisione

1. **Un'intestazione nuova in `geom2d`, `spline_fit.hpp`**, con la costante
   `kRelativeFitError` (2^-44), l'enumerazione `KnotParameterization`, i tipi
   `FitData`, `JoinedCurve` e `ChainPiece` e le funzioni `fitSpline`,
   `kinkSpline`, `joinToSpline` e `toPolyline`. Nessuna intestazione accettata
   cambia.
2. **`fitSpline` con tolleranza 0 è l'interpolazione di AutoCAD:** grado 3,
   nodi uguali ai parametri dei punti (distanze, loro radici o passi uguali),
   agganciati, m + 3 punti di controllo per m + 1 punti; agli estremi aperti
   la derivata data o la derivata seconda nulla; chiusa senza tangente la
   spline periodica, chiusa con la tangente la spline agganciata con quella
   derivata ai due estremi. Il primo e l'ultimo punto di controllo sono i punti
   estremi, bit per bit; gli altri entro `kRelativeFitError` · M della
   soluzione esatta.
3. **La tangente data** vale come versore moltiplicato per il rapporto fra la
   somma delle distanze e l'ultimo parametro: 1 con *Chord*, come AutoCAD; con
   *Square root* e *Uniform* è una scelta nostra, perché nessun file di AutoCAD
   ha una tangente con quei nodi (e Tecnigrafo le scrive senza punti di
   passaggio, D7, quindi AutoCAD non le rifà).
4. **Con una tolleranza diversa da 0** il metodo è nostro (D3): stessi nodi,
   stesso numero di punti di controllo e stesse condizioni agli estremi
   dell'interpolazione, estremi nei punti dati, ogni altro punto entro la
   tolleranza (più l'errore dichiarato). Quale curva fra quelle possibili non
   lo fissa il contratto.
5. **`kinkSpline`** fa lo spigolo di *Kink* come AutoCAD, con il nodo ripetuto
   quattro volte fra due punti di controllo uguali, che l'ADR 0019, punto 5,
   accetta.
6. **`joinToSpline`** unisce una catena già ordinata come AutoCAD: grado il più
   alto (almeno 3), razionale appena entra una curva che non è una spline,
   linee in un intervallo di parametro 1, archi e archi d'ellisse in tratti di
   al più un quarto di giro, spline prese nella loro forma agganciata
   all'intervallo utile (#475) con i nodi spostati (specchiati rispetto agli
   estremi dell'intervallo utile se invertite), giunzioni con il nodo
   ripetuto `grado` volte e un solo punto di controllo comune, con i pesi di
   ogni pezzo riscalati da un fattore positivo suo perché il peso iniziale
   sia 1 nel primo pezzo e quello finale del precedente negli altri (#468),
   sui pesi della forma agganciata.
   Aperta anche quando la catena si chiude, senza dati
   di passaggio. Nessuna tolleranza: l'inizio di ogni pezzo è sostituito dalla
   fine del precedente.
7. **`toPolyline`** mette i vertici sulla curva, ai nodi e sulla griglia che
   dimezza l'intervallo utile come AutoCAD, finché la distanza dalla curva sta
   sotto 0,004 · D · 10^(−precisione / 21), con D la diagonale dell'ingombro:
   la formula rifà le distanze di F4 e F5, il numero dei vertici di AutoCAD non
   è garantito.
8. **Determinismo:** la regola dell'ADR 0008, punto 5. I sistemi lineari delle
   interpolazioni (tridiagonali, o cicliche per le chiuse, a dominanza
   diagonale per le cubiche nei nodi) si risolvono in un ordine fisso; radici
   quadrate e coseni con gli strumenti deterministici di `robust`.
9. **Prestazioni**, obiettivo da misurare nella tappa: `fitSpline` con qualche
   decina di punti in qualche decina di microsecondi, così i grip di una spline
   per passaggi seguono il mouse; la tolleranza diversa da 0 può costare di
   più, ma resta sotto il millisecondo. La misura entra nelle note di rilascio.
10. **Obiettivi raggiungibili adottati.** Si garantiscono le curve di AutoCAD
    dove i file le determinano e gli errori dichiarati. **Non** si
    garantiscono, e restano fuori:
    - i punti di controllo di AutoCAD con una tolleranza diversa da 0 (D3);
    - il numero dei vertici della polilinea di AutoCAD;
    - le tangenti di AutoCAD con *Square root* e *Uniform*;
    - la scelta delle curve da unire e il loro ordine (Tecnigrafo).

## Contratto

Intestazione pubblica in bozza in questa pull request (ADR 0007, punto 15):

- `geom2d/include/solid_space/geom2d/spline_fit.hpp`:
  - `kRelativeFitError` = 2^-44;
  - `KnotParameterization` e `FitData` (i dati di passaggio del DXF);
  - `fitSpline`, con le condizioni agli estremi, la chiusura, la tolleranza;
  - `kinkSpline`;
  - `JoinedCurve`, `ChainPiece` e `joinToSpline`;
  - `toPolyline`.

Le diagnosi sono quelle di `diagnosis.hpp`, senza codici nuovi: per i dati di
passaggio `invalidValue` (valori non finiti, tolleranza negativa, troppi pochi
punti, due punti consecutivi uguali, tangente nulla) o `outOfDomain`; per i
pezzi dell'unione quelle di ciascun tipo, con l'indice del pezzo; per l'indice
di *Kink* e la precisione `invalidValue` con input 1. Le funzioni sono solo
dichiarate; il test `tests/geom2d/spline_fit_contract_test.cpp` controlla che
l'intestazione compili con le firme e le costanti dichiarate.

## Conseguenze

- Componente: `geom2d`, con un'intestazione nuova sopra `spline.hpp`; usa lo
  strumento delle spline e `elevateDegree` dell'ADR 0019. Nessuna dipendenza
  nuova.
- **Per Tecnigrafo** (lo decide il responsabile, con le schede di PT14, PT15 e
  PT21):
  - `SPLINE` *Fit* e i grip sui punti di passaggio: `fitSpline` sui dati di
    passaggio correnti, che restano in Tecnigrafo;
  - `SPLINEDIT` *Fit data* *Add*, *Delete*, *Move*, *Tangents*, *toLerance*,
    *Close* e *Open*: Tecnigrafo cambia i dati di passaggio e chiama di nuovo
    `fitSpline`; *Kink* con `kinkSpline`; *Purge* toglie i dati da sé; *Join*
    e `JOIN` con una spline come sorgente con `joinToSpline`, dopo aver scelto
    con la sua regola le curve contigue e il loro verso; *Polyline* con
    `toPolyline`, poi la `LWPOLYLINE`;
  - *Close* della `SPLINE` nuova e di `SPLINEDIT` dà la spline periodica, senza
    tangente; una spline chiusa letta da un file con la tangente salvata (la
    `SPLINE` vecchia) si rifà con quella tangente;
  - D3: una spline con tolleranza scritta con i punti di passaggio AutoCAD la
    rifà con il suo metodo, quindi in AutoCAD la curva cambia (sempre entro la
    tolleranza); è una decisione di Tecnigrafo, già segnalata al responsabile.
- **Rischi:** l'approssimazione con la tolleranza (metodo da scegliere e da
  rendere deterministico); i sistemi delle chiuse con pochi punti. Le curve di
  AutoCAD con tolleranza 0 sono determinate dalle prove: il rischio lì è basso.
- **Pacchetti, in via indicativa** (il piano lo scrive il responsabile
  all'apertura), dopo la revisione del contratto `[0.4-C]` e lo strumento delle
  spline (ADR 0019), ognuno con i suoi riferimenti: l'interpolazione con
  tolleranza 0, aperta e chiusa, e *Kink*; la tolleranza diversa da 0;
  l'unione; la polilinea.
- Fuori da questa richiesta: punto 10.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti prima da un
  agente diverso da chi scrive il codice (ADR 0004), con i valori di AutoCAD
  come verità e la tolleranza dichiarata ([ADR 0013](0013-esatto-dove-serve.md),
  punto 5):
  - le spline per passaggi di `autocad-spline-passaggi`, `autocad-spline-a-mano`,
    `autocad-spline-cv-a-mano` (F1–F4), `autocad-splinedit` (F1–F13),
    `autocad-curve-modifica` e `autocad-spline-snap`, con i punti di controllo e
    i nodi del file per la tolleranza 0, e la distanza dai punti dati per la
    tolleranza diversa da 0 (D3);
  - le unioni di `autocad-curve-modifica` (J2–J4), `autocad-curve-modifica-2`
    (J4, J5) e F3 di `autocad-splinedit`;
  - le polilinee di F4 e F5: i vertici sulla curva e la distanza massima sotto
    la formula, non il loro numero;
  - casi costruiti: due punti (un segmento), punti allineati, punti molto
    vicini e molto lontani fra loro (la dominanza diagonale tiene), chiuse con
    tre punti, alle scale dell'ADR 0009; le diagnosi nell'ordine.
- **Il criterio della richiesta** («`SPLINE` *Fit* dà i punti di controllo e i
  nodi di AutoCAD, o una spline entro la tolleranza; `SPLINEDIT` e `JOIN`
  danno le spline dei file di prova») diventa un criterio di chiusura della
  tappa, controllato dal lato di Tecnigrafo con PT14 (ADR 0007, punto 11).
