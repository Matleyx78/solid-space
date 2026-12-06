# [0.4-PS10] `geom2d`: `part`, `insertKnot`, `elevateDegree`

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #391
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sui pezzi delle chiuse e sulle semirette
- **Riferimenti:** issue `[0.4-RS10a]` (#389), agente claude, fascia forte;
  `[0.4-RS10b]` (#390), agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/spline.hpp` (`part`,
  `insertKnot`, `elevateDegree`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS2
  (#371); RS10a (#389), RS10b (#390)
- **Sblocca in Tecnigrafo:** con altri, PT15 (*Refine*: *Add control point* ed
  *Elevate order*), PT18 (i pezzi di `TRIM` e il prolungamento di `EXTEND`),
  PT20 (la parte tenuta di una spline) e PT22 (`BREAK`, `LENGTHEN` *Total*)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0019](../../adr/0019-spline-nel-piano.md) (Valutazione,
  «prove eseguite»; Decisione, punti 3, 7 e 8); `spline.hpp`, `Spline` (il
  prolungamento, l'estremo stazionario), `SplinePosition` (la cucitura #354,
  #337), `part`, `insertKnot`, `elevateDegree`; `geom2d/src/spline_meaning.hpp`
  (PS2)

## File

- `geom2d/src/spline_edit.cpp` (nuovo)
- `tests/geom2d/spline_edit_test.cpp` (nuovo)
- `tests/corpus/esegui/op_spline_edit.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS10a.txt` e `0.4-RS10b.txt`

Nessun `CMakeLists.txt`.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `spline.hpp`:

```cpp
[[nodiscard]] Result<Spline> part(const Spline& spline, SplinePosition first,
                                  SplinePosition second);
[[nodiscard]] Result<Spline> insertKnot(const Spline& spline, double parameter);
[[nodiscard]] Result<Spline> elevateDegree(const Spline& spline, int newDegree);
```

- **`part`**: il tratto fra le due posizioni come spline agganciata, con i nodi
  presi dalla spline (i parametri delle posizioni compresi), il grado della
  spline e i pesi solo se li ha (inserimento dei nodi fino a grado volte nei due
  parametri). Su una chiusa, il tratto che passa dall'inizio ha i nodi dopo
  l'inizio spostati di u_n − u_p e l'inizio come nodo interno ripetuto grado
  volte (B11); due posizioni uguali danno la curva intera aperta lì; u_n e u_p
  sono la stessa posizione (#354). Una posizione su una semiretta aggiunge il
  tratto dritto di AutoCAD, con grado punti di controllo equidistanti, il peso
  del punto d'estremo e il parametro che continua; all'estremo stazionario
  (#336) con la direzione e la velocità della `Spline`. Estremi del pezzo uguali
  a `pointAt` delle posizioni, bit per bit (lo stesso punto arrotondato di PS2);
  nodi oltre il dominio come dice l'intestazione (#338). Su una chiusa
  razionale, il tratto che passa dall'inizio dà `outOfDomain` sulla seconda
  posizione (dato 2) se i pesi dei due tratti agganciati, scalati per
  condividere un solo peso all'inizio, hanno il più grande oltre
  `kMaxSplineWeightRatio` volte il più piccolo (#444); l'inizio resta un nodo
  ripetuto grado volte, mai un punto di controllo doppio con due pesi.
- **`insertKnot`**: algoritmo di Boehm, un nodo una volta, la stessa curva entro
  `kRelativePointError` · M.
- **`elevateDegree`**: l'elevazione classica sugli archi di Bézier e la
  ricomposizione, con i nodi di #339 (ogni valore distinto dell'intervallo utile
  ripetuto t volte in più, i nodi fuori dall'intervallo di una non agganciata
  invariati); grado uguale: la spline com'è. Le diagnosi si decidono sui
  coefficienti omogenei esatti dell'elevazione classica, senza fattore comune
  (#464; i punti non usati di un estremo con il nodo ripetuto più di grado + 1
  volte restano quelli della spline, #335): se i pesi esatti non sono tutti
  maggiori di zero, o il più grande supera `kMaxSplineWeightRatio` volte il
  più piccolo, `outOfDomain` sul grado nuovo (dato 1); dopo, lo stesso per un
  punto di controllo esatto oltre `kMaxCoordinate`. Le due fasce sono quelle
  dell'intestazione. I campi della spline restituita sono costruzioni
  arrotondate da quei valori esatti, con i pesi a meno di un fattore comune
  positivo: promettono l'errore sui punti e i controlli dei dati, che una
  spline restituita passa sempre; i punti di controllo non usati, invece,
  sono quelli della spline bit per bit (i loro pesi arrotondati come gli
  altri).

### Casi di verifica (per RS10a e RS10b)

| Dato | Forma in `ingresso` |
|---|---|
| spline | la forma di PS1, sotto la chiave `spline` |
| posizioni | `prima`, `seconda`: posizioni sulla spline (forma di PS1) |
| parametro | `parametro`, un numero |
| grado nuovo | `grado`, un intero |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `splinePart` | `spline`, `prima`, `seconda` | `grado`, `nodi`, `numero_punti_di_controllo` (esatti), `inizio`, `fine` (bit per bit), `punti_ai_parametri`; oppure `diagnosi` (`dato` 0, 1 o 2) |
| `splineInsertKnot` | `spline`, `parametro` | come sopra, più `punti_di_controllo` quando la verità viene da AutoCAD; oppure `diagnosi` (`dato` 0 o 1) |
| `splineElevateDegree` | `spline`, `grado` | come `splineInsertKnot` |

`punti_ai_parametri` è una lista di `{"parametro", "punto"}`: l'operazione
calcola `pointAt` della spline restituita a ogni parametro e lo confronta con
il punto della curva esatta, entro l'errore dichiarato. I nodi sono copiati
dalla spline: esatti. I punti di controllo di AutoCAD (V1, V3, V5, V10) si
confrontano con una tolleranza dichiarata di 1e-9 relativa a M: su nodi dati la
rappresentazione della curva è unica, e la tolleranza copre l'arrotondamento
di AutoCAD.

**RS10a** (fascia forte; curve esatte con `fractions` sui `double`) copre
almeno:

- `part` di una chiusa attraverso l'inizio (nodi oltre u_n, nodo ripetuto
  grado volte all'inizio), con due posizioni uguali (la curva intera aperta),
  con u_n e u_p come seconda posizione (#354);
- `part` con una posizione su ciascuna semiretta, anche con l'estremo
  stazionario (#336) e con una spline razionale (il peso del punto d'estremo);
- `part` di una non agganciata; due posizioni uguali su una aperta
  (`degenerateCurve`); un pezzo i cui nodi uscirebbero dal dominio
  (`outOfDomain` sulla posizione, #338);
- `insertKnot` a un nodo già ripetuto fino a grado − 1 volte, a uno ripetuto
  grado volte (`invalidValue`), agli estremi dell'intervallo (`outOfDomain`);
- `elevateDegree` di una non agganciata (#339), a grado uguale, fino a 10,
  verso un grado più basso (`invalidValue`).

I pesi oltre il dominio attraverso l'inizio di una chiusa razionale (#444) non
sono in RS10a, chiusa prima della decisione: li prova un test richiesto (sotto).
Lo stesso per i pesi e i punti di controllo di `elevateDegree` fuori dal
dominio (#464).

**RS10b** (fascia leggera) copre almeno, dai file di AutoCAD (RS0):

- `BREAK` della spline a y 500 di `autocad-curve-modifica`, B11 di
  `autocad-break-lengthen`, BK1–BK4 e BP1–BP4 di `autocad-spline-cv-a-mano`, i
  `BREAK` con lo stesso punto due volte sulle spline chiuse di
  `autocad-curve-modifica-3`: le posizioni dai punti indicati della ricetta
  (il parametro del punto più vicino, calcolato in modo indipendente), i pezzi
  del file come verità;
- V1 (*Add control point*, il nodo 0,9777719048903474 del file) e V3 (*Elevate
  order* 6) di `autocad-splinedit`; V5 e V10 di `autocad-spline-vertici`;
- le diagnosi: spline non valida (dato 0), posizioni e parametri NaN (dato 1 e
  2), grado nuovo oltre 10.

## Regole della tappa che valgono qui

- **Contratto:** `spline.hpp` non cambia, commenti compresi. Se qualcosa manca
  o non torna, fermati come dice AGENTS.md.
- **Gli interni** di PS2 si usano senza cambiarli: gli estremi dei pezzi sono
  il punto arrotondato di PS2, lo stesso di `pointAt`.
- **Determinismo** (ADR 0019, punto 10): calcolo nei `.cpp`, nessuna
  trigonometria.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `spline_edit_test.cpp`: `part` di due pezzi consecutivi ricompone la curva
  (ogni punto entro l'errore); `insertKnot` ed `elevateDegree` lasciano la
  curva entro l'errore su una griglia di parametri; `part` delle due
  semirette continua con la prima derivata (con l'estremo stazionario, con la
  direzione); su dati generati in modo deterministico.
- `spline_edit_test.cpp`: l'esempio di #444 (grado 1, nodi
  `[0,0,1,2,3,4,4]`, controlli `[(0,0),(1,0),(1,1),(0,1),(0,0)]`, pesi
  `[1,2048,1,1,2048]`, da `{inside, 3}` a `{inside, 1}`; pesi agganciati
  proporzionali a `[1,2048,4194304]`, rapporto `2^22`) dà `outOfDomain` con
  `input` 2; la stessa spline con pesi `[1,2,1,1,2]` (rapporto agganciato 4,
  lontano dal limite) dà il pezzo, con nodi `[3,3,4,5,5]` e tre punti di
  controllo.
- `spline_edit_test.cpp`: gli esempi di #464, tutti di grado 3 con nodi
  `[0,1,2,3,4,5,6,7,8,9]`, elevati al grado 4 (nodi del risultato
  `[0,1,2,3,3,4,4,5,5,6,6,7,8,9]`, nove punti di controllo):
  - controlli `[(0,0),(1,2),(2,-1),(3,1),(4,-2),(5,1)]`, pesi
    `[1,1,32,32,1,1]` (pesi esatti `[-7/24, 43/12, 33/2, 353/12, 32, 353/12,
    33/2, 43/12, -7/24]`): `outOfDomain` con `input` 1;
  - gli stessi controlli con pesi `[1,1,a,a,1,1]`, a = 25 − 2^-12 (pesi
    esatti tutti positivi, il primo e l'ultimo 1/98304, il più grande
    102399/4096; rapporto 2457576, oltre 2^20): `outOfDomain` con `input` 1;
  - gli stessi controlli con pesi `[1,1,2,2,1,1]` (pesi esatti
    `[23/24, 13/12, 3/2, 23/12, 2, 23/12, 3/2, 13/12, 23/24]`, rapporto 48/23):
    la spline elevata, con i nodi detti, nove pesi maggiori di zero, i
    controlli dei dati superati e la curva entro l'errore sui punti su una
    griglia di parametri (i pesi restituiti sono arrotondati e a meno di un
    fattore comune: il test non li confronta con quelli esatti);
  - senza pesi, controlli `[(2^50,0),(2^50,0),(-2^50,0),(0,0),(0,0),(0,1)]`
    (il primo punto di controllo esatto del risultato ha x = 13/12 · 2^50):
    `outOfDomain` con `input` 1.
- `spline_edit_test.cpp`: i punti non usati di un estremo con il nodo ripetuto
  più di grado + 1 volte (#335, #464), con grado 3, nodi
  `[0,0,0,0,0,1,2,3,4,5,6,7]` (lo 0 cinque volte), controlli
  `[(-7,5),(0,0),(1,2),(2,-1),(3,1),(4,-2),(5,1),(6,0)]` (il primo non usato),
  elevati al grado 4 (nodi del risultato
  `[0,0,0,0,0,0,1,1,2,2,3,3,4,4,5,6,7]`, lo 0 sei volte, dodici punti di
  controllo, il primo non usato):
  - pesi `[3,1,1,1,8,8,1,1]` (pesi esatti `[3, 1, 1, 1, 19/12, 9/2, 89/12, 8,
    89/12, 9/2, 19/12, 17/24]`, rapporto 192/17): la spline elevata, con i
    nodi detti, dodici punti di controllo di cui il primo `(-7,5)` bit per bit,
    dodici pesi maggiori di zero, i controlli dei dati superati e la curva
    entro l'errore sui punti su una griglia di parametri;
  - pesi `[786432,1,1,1,8,8,1,1]` (786432 = 3 · 2^18; spline valida, rapporto
    3 · 2^18): i pesi esatti dei punti usati sono gli stessi (il più piccolo
    17/24) e quello del punto non usato resta 786432, quindi il rapporto è
    18/17 · 2^20, oltre 2^20: `outOfDomain` con `input` 1. Senza il peso del
    punto non usato il rapporto sarebbe 192/17: il caso prova che quel peso
    resta e conta.
- I casi di RS10a e RS10b passano.

## Fatto quando

- `part`, `insertKnot` ed `elevateDegree` sono realizzate come dichiara
  `spline.hpp`.
- I casi di `[0.4-RS10a]` e `[0.4-RS10b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

V1 di `autocad-splinedit.dxf`: la spline di base per vertici (entità `A5`;
la copia del caso V1 è la stessa spostata di −45 in y, che non cambia i
parametri) con il nodo che AutoCAD ha inserito, letto dal risultato (entità
`B6`):

```json
{ "versione": 1, "id": "spline-nodo-v1-add-control-point", "componente": "geom2d",
  "ingresso": { "operazione": "splineInsertKnot",
    "spline": { "grado": 3, "nodi": [0, 0, 0, 0, 1, 2, 2, 2, 2],
                "punti_di_controllo": [[131.9, 13.6], [144.3, 32.4], [159.1, 17.2],
                                       [173.6, 35.8], [188.2, 12.9]] },
    "parametro": 0.9777719048903474 } }
```

Negli altri casi: `splineElevateDegree` della stessa a grado 5 (V3: entità
`B8`, 9 punti di controllo, nodi 0 ×6, 1 ×3, 2 ×6).

- **Strumenti:** le forme `spline` e `posizione sulla spline` di PS1, in
  «Dipende da» di RS10a e RS10b; il validatore di `main`. Le fonti (DXF e
  ricette) le registra RS0.
- **Dipendenze:** PS2 (il significato, il prolungamento, `pointAt` per
  `punti_ai_parametri`).
- **Fonte:** `spline.hpp` e ADR 0019 (B11, *Elevate order*, *Add control
  point*).
- **Regole già scritte:** la cucitura (#354), l'estremo stazionario (#336), i
  nodi di `part` oltre il dominio (#338), i pesi di `part` attraverso la
  cucitura di una chiusa razionale (#444), i nodi di `elevateDegree` (#339),
  i pesi e i punti di controllo di `elevateDegree` fuori dal dominio (#464).
- **Risposte condivise:** nessuna. Funzioni nuove; RT16, RT18, RT20 e RT22 di
  Tecnigrafo nascono dopo, con il sottomodulo a questo pacchetto o dopo.
