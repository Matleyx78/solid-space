# [0.4-PS16] `geom2d`: `fillet` di curve qualsiasi

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #408
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sul lato locale della spline, sulla parte tenuta e sulle
  fasce decisione per decisione
- **Riferimenti:** issue `[0.4-RS16a]` (#406), agente claude, fascia forte;
  `[0.4-RS16b]` (#407), agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/any_tangency.hpp`
  (`AnyTangencyPoint`, `AnyFillet`, `fillet` per `AnyCurve`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS4
  (#373), PS7 (#382), PS8 (#385); RS16a (#406), RS16b (#407)
- **Sblocca in Tecnigrafo:** con PS10, PT20 (`FILLET` con ellissi e spline)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0022](../../adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md)
  (Valutazione, `FILLET` dai file; Decisione, punti 4 e 7); `any_tangency.hpp`,
  da `AnyTangencyPoint` alla fine; `tangency.hpp` (`fillet()` e le sue regole
  1–5, `tangentCircleNear()`, `KeptPart`); `geom2d/src/any_pairs.hpp` (PS8) e
  `curve_pair.hpp` (PS4); `spline.hpp`, `nearest` (PS7)

## File

- `geom2d/src/any_fillet.cpp` (nuovo)
- `tests/geom2d/any_fillet_test.cpp` (nuovo)
- `tests/corpus/esegui/op_any_fillet.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS16a.txt` e `0.4-RS16b.txt`

Nessun `CMakeLists.txt`; `spline_tangency.cpp` di PS7 non si tocca.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `any_tangency.hpp`:

```cpp
struct AnyTangencyPoint { Point2 point; AnyPosition position; };
struct AnyFillet { TangencyOutcome outcome; Point2 center; double radius;
                   AnyTangencyPoint onFirst; AnyTangencyPoint onSecond;
                   KeptPart keepFirst; KeptPart keepSecond; bool semicircle;
                   Arc arc; double bulge; };
[[nodiscard]] Result<AnyFillet> fillet(const AnyCurve& first, Point2 pickFirst,
                                       const AnyCurve& second, Point2 pickSecond, double radius);
```

- **Due curve di `curves.hpp`:** `fillet()` di `tangency.hpp`, bit per bit, con
  la stazione come parametro.
- **Con un'ellisse o una spline**, le regole di `fillet()` con i cambiamenti
  dell'intestazione: niente regola 1; nella regola 2 i punti comuni delle curve
  prolungate da `intersect` (PS8, `any_pairs.hpp`), un tratto in comune dà
  `infinitelyMany`; nella regola 3 i centri sono i punti comuni dei due luoghi
  dei punti a distanza r da ciascuna curva prolungata, sui lati indicati, con il
  risolutore di PS4; il lato di un'ellisse è dentro o fuori dall'ellisse intera,
  quello di una spline il lato locale rispetto alla tangente nel suo punto più
  vicino al punto indicato (`nearest`, PS7), con `ambiguousPick` sulla curva e
  allo spigolo con i due lati diversi (#351); il più vicino ai punti indicati
  come `tangentCircleNear()`; regole 4 e 5, con un arco d'ellisse che si
  allunga lungo la sua ellisse e una spline lungo le semirette
  (`radiusTooLarge` se dovrebbe tornare indietro); ellisse intera e spline
  chiusa senza estremi (#355).
- **Gli esiti non risolti di PS3 e PS4** (intervalli e celle non risolte) non
  sono zone vicine: si trattano come dice la scheda di [PS4](PS4-due-curve.md)
  («le celle non risolte, a valle»), senza allargare la fascia.
- **Le fasce**, decisione per decisione (#352), e il dominio del punto m del
  bulge (#353), come dice l'intestazione.

### Casi di verifica (per RS16a e RS16b)

| Dato | Forma in `ingresso` |
|---|---|
| curve | due curve qualsiasi (forma di PS1), sotto le chiavi `prima` e `seconda` |
| punti indicati | `punto_prima`, `punto_seconda` |
| raggio | `raggio`, un numero |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `anyFillet` | `prima`, `punto_prima`, `seconda`, `punto_seconda`, `raggio` | le chiavi dell'operazione `fillet` della 0.2 (`esito`, `centro`, `raggio`, `sulla_prima`, `sulla_seconda`, `parte_prima`, `parte_seconda`, `semicerchio`, `arco`, `bulge`), con le posizioni nella forma di PS1; oppure la proprietà `sulle_curve`; oppure `diagnosi` (`dato` 0–4) |

`sulle_curve` vero vuol dire che ogni punto di tangenza sta entro l'errore dalla
sua curva (`pointAt` del parametro per una spline, `nearest` per un'ellisse).
Errori: quelli di `tangency.hpp` per due curve di oggi,
`kRelativeNearestError · max(N, |p|)` con un'ellisse o una spline.

**RS16a** (fascia forte; centri e punti di tangenza come radici certificate a
molte cifre) copre almeno:

- ogni coppia di tipi con un'ellisse o una spline (segmento, arco, cerchio,
  pezzo di polilinea, ellisse, spline), dai due lati;
- il lato locale della spline: punti indicati ai due lati, sulla curva
  (`ambiguousPick`), a uno spigolo con i lati diversi (`ambiguousPick`, #351);
- la tangenza sul prolungamento (semiretta di una spline, ellisse di un arco) e
  `radiusTooLarge` quando la spline dovrebbe tornare indietro su una semiretta;
- il raggio zero all'incrocio (regola 2) e su un tratto in comune
  (`infinitelyMany`); ellisse intera e spline chiusa senza estremi (#355);
- F3 di `autocad-curve-modifica` (due ellissi: il risultato del contratto, che
  Tecnigrafo poi rifiuta); due curve di oggi: lo stesso risultato di un caso
  già obbligatorio di `fillet` della 0.2.

**RS16b** (fascia leggera) copre almeno, dai file di AutoCAD (RS0), con le
curve di partenza dalle ricette:

- F1 di `autocad-curve-modifica` e F3 e F6 di
  `autocad-curve-modifica-2` (F6 con il raggio zero): l'arco e le curve
  tagliate del file sono la verità;
- F2 e F4 di `autocad-curve-modifica` e F2, F4 e F5 di
  `autocad-curve-modifica-2`: il caso scrive il risultato del contratto; nella
  `provenienza` registra anche il cerchio diverso scelto da AutoCAD (ADR 0022,
  «Valutazione»). Per F2 di `autocad-curve-modifica` il centro del contratto è
  (158,7210119293; 339,9922970861), il candidato scelto da
  `tangentCircleNear()`;
- F1 di `autocad-curve-modifica-2`: il caso scrive il cerchio di AutoCAD con
  l'arco corto del contratto (154,55°, da 209,39° a 3,95°); nella `provenienza`
  registra che AutoCAD tiene la spline dall'inizio e usa l'arco lungo di
  205,45°;
- le diagnosi: curve non valide (dato 0 e 1), raggio negativo e NaN (dato 2),
  punti indicati NaN (dato 3 e 4).

## Regole della tappa che valgono qui

- **Contratto:** `any_tangency.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Esatto dove lo era:** con due curve di oggi le decisioni di `tangency.hpp`;
  con un'ellisse o una spline la fascia (ADR 0022, punto 4), e nessun caso la
  impone.
- **Gli interni** di PS4 e PS8 e la funzione pubblica di PS7 si usano senza
  cambiarli.
- **Determinismo** (ADR 0022, punto 9): trigonometria solo con `robust`.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `any_fillet_test.cpp`: con due curve di oggi lo stesso risultato di
  `tangency.hpp`; il cerchio del raccordo tangente alle due curve entro
  l'errore e sui lati indicati (ADR 0022, «Proprietà»); scambiare le curve
  scambia i risultati; su dati generati in modo deterministico.
- I casi di RS16a e RS16b passano.

## Fatto quando

- `fillet` per `AnyCurve` è realizzata come dichiara `any_tangency.hpp`.
- I casi di `[0.4-RS16a]` e `[0.4-RS16b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

F4 di `autocad-curve-modifica.dxf`, raggio 3,1: la spline per i punti di
passaggio della ricetta (310, 315), (325, 340), (340, 320), (355, 345),
(370, 318), scelta in (310, 315), e la linea (362, 300)–(362, 360), scelta in
(362, 358). Nel file la spline tenuta va da (361,64; 340,62) a (370; 318)
(entità `A5`) e l'arco è `CE`. Non è il risultato del contratto: il lato locale
è la sinistra della spline, il centro è (358,9; 348,2976375701), la spline è
tenuta dall'inizio fino al parametro 88,768 e l'arco è quello corto; il caso
registra questi valori e cita `CE` nella `provenienza`:

```json
{ "versione": 1, "id": "raccordo-f4-spline-linea", "componente": "geom2d",
  "ingresso": { "operazione": "anyFillet",
    "prima": { "spline": { "grado": 3,
      "nodi": [0, 0, 0, 0, 29.1547594742265, 54.1547594742265, 83.309518948453,
               114.196409371414, 114.196409371414, 114.196409371414, 114.196409371414],
      "punti_di_controllo": [[310.0, 315.0], [314.709024492905, 329.35492833566747],
        [323.4560041754831, 356.0191061682803], [341.54530407978143, 301.15443612628053],
        [355.271438858205, 363.85358653662854], [364.9969563739527, 333.57568941357766],
        [370.0, 318.0]] } },
    "punto_prima": [310, 315],
    "seconda": { "segmento": { "inizio": [362, 300], "fine": [362, 360] } },
    "punto_seconda": [362, 358],
    "raggio": 3.1 } }
```

I punti di controllo qui sono quelli di T2 (entità `8E`, gli stessi punti di
passaggio spostati di (200, 290)) spostati in `double`: RS16b li ricava dai
punti di passaggio con l'interpolazione di AutoCAD (ADR 0023, prove eseguite),
in modo indipendente, e controlla che il pezzo `A5` del file stia sulla spline
così ottenuta.

- **Strumenti:** la forma `curva qualsiasi` di PS1, in «Dipende da» di RS16a e
  RS16b; il validatore di `main`. Le fonti (DXF e ricette) le registra RS0.
- **Dipendenze:** PS8 (i punti comuni della regola 2), PS4 (i centri), PS7
  (`nearest` per il lato e per la proprietà `sulle_curve`).
- **Fonte:** `any_tangency.hpp` e ADR 0022 (F1–F6 dei file).
- **Regole già scritte:** le regole 1–5 di `tangency.hpp` con i cambiamenti
  dell'intestazione; #351, #352, #353, #355.
- **Risposte condivise:** nessuna. `fillet` su `AnyCurve` è nuova; con due curve
  di oggi ripete `tangency.hpp` senza cambiare nessun caso. RT20 di Tecnigrafo
  nasce dopo, con il sottomodulo a questo pacchetto.
