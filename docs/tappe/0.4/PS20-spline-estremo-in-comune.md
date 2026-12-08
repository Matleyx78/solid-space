# [0.4-PS20] `geom2d`: il punto comune di due spline su un estremo in `intersect`

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #488
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno medio. La revisione di Codex è mirata,
  in fascia forte, sui punti doppi e sui punti ripetuti accanto a un tratto
- **Riferimenti:** issue `[0.4-RS20]` (#487), agente codex, fascia forte
- **Contratto:** `geom2d/include/solid_space/geom2d/any_curve.hpp`
  (`intersect`), che non cambia
- **Nasce da:** difetto [#486](https://github.com/Matleyx78/solid-space/issues/486);
  decisione del responsabile del 2026-12-08
  ([DECISIONI.md](../../DECISIONI.md), «Due spline con un estremo in comune»);
  aggiunto a tappa aperta (sezione 8 del piano)
- **Dipende da:** PS16 (#408), PS18 (#470), RS20 (#487)
- **Sblocca in Tecnigrafo:** niente; migliora PT20 (Matleyx78/tecnigrafo#1116,
  raggio zero), PT13 (Matleyx78/tecnigrafo#1101) e PT18
  (Matleyx78/tecnigrafo#1108)
- **Componente:** `geom2d`
- **Da leggere:** la issue #486 (i dati e i risultati di oggi); `any_curve.hpp`
  fino a `intersect` («Band»); la scheda di [PS18](PS18-spline-vicine.md); in
  `geom2d/src/spline_pairs.cpp` il commento in testa («Two splines»),
  `nearestOn`, `splineSpans` e `twoSplines`

## File

- `geom2d/src/spline_pairs.cpp` (di PS8 e PS18)
- `tests/geom2d/spline_pairs_ends_test.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS20.txt`

Nessun `CMakeLists.txt`. `any_curve.hpp`, `curve_pair.*`, `spline_pairs_near.*`,
`any_fillet.cpp` (di PS19, #484) e i test di PS8, PS16 e PS18 non si toccano. Se
serve un altro file, dillo prima, con il motivo, e fermati.

## Cosa fare

**Il difetto.** Un punto comune che cade esattamente su un estremo di una spline
non è un incrocio certificato ma una zona vicina. `splineSpans` decide se in un
gruppo di zone c'è un incrocio dal lato in cui sta la prima spline alle due
estremità del gruppo. Se un'estremità del gruppo è l'estremo della spline, e
quell'estremo sta sull'altra, il lato lì non c'è (`side` zero), e il gruppo non
dà nessun punto. Le ricerche con le semirette non lo recuperano. Basta che
l'estremo sia a 0,1 δ dall'altra spline perché con il prolungamento il punto
torni.

**Il risultato voluto.**

1. **Dove il contratto lo fissa** (le spline, come prese, si attraversano nel
   punto): un punto `crossing`.
2. **Dove il contratto è libero** (una spline non prolungata finisce nel punto
   comune, o le tangenti lì sono uguali): **un punto**, come fra una spline e un
   segmento. È la decisione del 2026-12-08, una scelta dentro ciò che il
   contratto lascia libero. Il contatto è `crossing` se le rette tangenti sono
   diverse e `touching` se sono la stessa.

**Come.** La scelta è dell'esecutore. In una prova fuori dal repository bastava
trattare gli estremi delle spline aperte come il codice tratta già gli spigoli:
un estremo del gruppo entro `kTinyFraction · δ` dall'altra spline è un punto. Con
quella prova passavano i 522 test e casi esistenti scelti per `intersect`,
`intersectAlong` e `fillet`, ma restavano tre errori da evitare:

- **il punto ripetuto accanto a un tratto.** Due spline dritte una di seguito
  all'altra, prolungate, hanno un solo tratto in comune, e il punto di giunzione
  non va anche in `points` («Their ends are not repeated in points», e vale per
  ogni punto dentro il tratto). Lo stesso per una cuspide, dove la semiretta di
  una spline ricopre quella dell'altra;
- **il punto doppio sulla cucitura.** L'estremo di una spline aperta sulla
  cucitura di una chiusa dava due punti, uno per il primo e uno per l'ultimo
  parametro: è un passaggio solo, con la posizione della cucitura (#354);
- **il contatto agli estremi stazionari** (punti di controllo ripetuti): la
  derivata è nulla, e la tangente è la direzione della semiretta, non la
  derivata prima.

**Vincoli.**

- **Contratto:** `any_curve.hpp` non cambia, commenti compresi.
- **Nessuna fascia si allarga:** senza prolungamento, un estremo lontano più di
  δ dall'altra spline non dà punti.
- **Passaggi distinti restano distinti** (#344): un anello di due spline ha due
  punti, uno per estremo.
- **I casi esistenti** non cambiano.
- **Simmetria** (#342): scambiare gli ingressi dà gli stessi bit.
- **Determinismo** (ADR 0021, punto 9): le operazioni ammesse dal commento in
  testa a `spline_pairs.cpp`, che si aggiorna.
- File comuni: `spline_pairs.cpp` è di PS8 e PS18, già uniti; nessun altro
  pacchetto aperto lo tocca. PS20 e PS19 possono andare in parallelo.

### Casi di verifica (per RS20)

Il vocabolario è quello di `anyIntersect` ([PS8](PS8-intersezioni.md), «Casi di
verifica») e di `anyFillet` ([PS16](PS16-raccordi.md), «Casi di verifica»).
Errori: `kRelativeNearestError · max(N, |p|)`. Entro δ da un estremo la
posizione è libera: si scrive il parametro con la sua tolleranza, non
`posizione`.

**RS20** (fascia forte; i punti si calcolano con aritmetica esatta, e si
controlla a parte che non ce ne siano altri) copre almeno, con nodi agganciati
da 0 a 1 e **tutte e due le spline prolungate** salvo dove detto:

- grado 1 ad angolo: (0,0), (10,0) e (10,0), (10,10): solo (10,0);
- l'estremo della prima sull'interno della seconda: (0,0), (10,0) e (10,−5),
  (10,10): solo (10,0). Anche con la seconda non prolungata, perché la prima la
  attraversa lo stesso;
- grado 2 ad angolo, la fine della prima sull'inizio della seconda: (0,0),
  (5,10), (10,0) e (10,0), (13,5), (20,3): (−50,−100) e (10,0);
- le stesse con la prima in verso opposto, cioè con l'inizio in comune;
- un anello di due spline: (0,0), (5,10), (10,0) e (10,0), (5,−6), (0,0): (0,0)
  e (10,0);
- l'estremo sulla cucitura di una chiusa, che lì ha uno spigolo: grado 2, nodi
  `[0,0,0,1,2,3,3,3]`, punti (10,0), (14,6), (20,0), (14,−6), (10,0), e la
  spline di grado 1 (0,0), (10,0): (10,0), una volta sola, e (18,5; 0);
- `anyFillet` con raggio zero: le due di grado 1 ad angolo, scelte in (5,0) e
  (10,5): spigolo (10,0), parti `fromStart` e `toEnd`; le due di grado 2 ad
  angolo, scelte in (5,5) e (14,3): spigolo (10,0), non (−50,−100);
- almeno un caso di `anyFillet` con gli ingressi scambiati. `anyIntersect`
  prova già lo scambio.

## Test richiesti

- `spline_pairs_ends_test.cpp`:
  - i casi di RS20, anche a scale 10⁻³ e 10⁴, traslati di (10⁵, 5·10⁴) e con i
    nodi da 1 a 2;
  - le stesse coppie con le altre tre combinazioni di prolungamento: il punto
    comune c'è sempre, una volta sola;
  - due spline una di seguito all'altra con la stessa tangente: (0,0), (5,10),
    (10,0) e (10,0), (12,−4), (20,−3): un punto, `touching`; quelle dritte (0,0),
    (10,0) e (10,0), (20,0): un punto senza prolungamento, un tratto e nessun
    punto con il prolungamento;
  - una cuspide: (0,0), (5,10), (10,0) e (10,0), (8,4), (20,9): un punto senza
    prolungamento; con il prolungamento di tutte e due, il tratto in comune delle
    semirette e nessun punto;
  - gli estremi stazionari: grado 3, (0,0), (3,8), (10,0), (10,0) e (10,0),
    (10,0), (13,5), (20,3): (10,0), `crossing`;
  - l'estremo della prima a ±0,1 δ, ±0,7 δ, ±2 δ e ±10⁻⁹ da una spline
    verticale: con il prolungamento sempre un punto; senza, nessuno quando
    l'estremo si ferma a più di δ prima;
  - `intersectAlong` con un ospite e un bordo che hanno un estremo in comune: un
    taglio;
  - scambiare gli ingressi dà gli stessi bit.
- I casi di RS20, RS8a, RS8b, RS11a, RS11b e RS18 e i test esistenti passano.

## Fatto quando

- `intersect` di due spline dà, una volta sola, il punto comune che cade su un
  estremo, con e senza prolungamento, e nessun punto ripete un tratto in comune.
- `fillet` con raggio zero fra due spline unite ad angolo mette lo spigolo nel
  punto in cui sono unite.
- I casi di `[0.4-RS20]` passano e il suo file è cancellato da `in-attesa/`.
- La pull request chiude anche la #486 (`Closes #486`).
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

Le due spline di grado 2 ad angolo, prolungate. La prima finisce in (10,0) con la
direzione (5,−10), la seconda parte da lì con la direzione (3,5): le rette sono
diverse, e il punto è un incrocio. Gli altri punti possono venire solo dalle
semirette. Quella iniziale della prima, (0,0) − s(5,10), e quella iniziale della
seconda, (10,0) − t(3,5), si incontrano per s = 10 e t = 20, in (−50,−100). La
semiretta finale della prima sta sotto y = 0 e va verso destra; quella finale
della seconda, (20,3) + t(7,−2), la incontrerebbe solo per t < 0. In ordine lungo
la prima: (−50,−100), poi (10,0).

```json
{ "versione": 1, "id": "intersezione-spline-due-estremo-in-comune-prolungate", "componente": "geom2d",
  "ingresso": { "operazione": "anyIntersect",
    "prima": { "spline": { "grado": 2, "nodi": [0, 0, 0, 1, 1, 1],
      "punti_di_controllo": [[0, 0], [5, 10], [10, 0]] } },
    "prolunga_prima": "extended",
    "seconda": { "spline": { "grado": 2, "nodi": [0, 0, 0, 1, 1, 1],
      "punti_di_controllo": [[10, 0], [13, 5], [20, 3]] } },
    "prolunga_seconda": "extended" } }
```

- **Strumenti:** la forma `curva qualsiasi` di PS1 e le operazioni di PS8 e
  PS16, su `main`; il validatore di `main`.
- **Dipendenze:** nessun pacchetto aperto: PS1, PS8 e PS16 sono uniti.
- **Fonte:** `any_curve.hpp` e ADR 0021; `any_tangency.hpp`, regola 2; la issue
  #486.
- **Regole già scritte:** la fascia di `intersect` (#342, #343, #344); la
  cucitura di una chiusa (#354).
- **Risposte condivise:** nessuna. I casi di RS8a a un estremo hanno una spline
  con un segmento e non cambiano.
