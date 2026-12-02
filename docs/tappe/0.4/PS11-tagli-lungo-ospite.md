# [0.4-PS11] `geom2d`: `intersectAlong`, `toAnyCurve`, `onSameEllipse`

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #394
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sull'unione dei tagli e su `onSameEllipse` al confine di
  epsilon
- **Riferimenti:** issue `[0.4-RS11a]` (#392), agente claude, fascia forte;
  `[0.4-RS11b]` (#393), agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/any_curve.hpp`
  (`toAnyCurve`, `AnyCutterContact`, `AnyCut`, `AnyCutterOverlap`,
  `AnyHostIntersections`, `intersectAlong`, `onSameEllipse`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS8
  (#385); RS11a (#392), RS11b (#393)
- **Sblocca in Tecnigrafo:** con PS10 e PS7, PT18 (`TRIM` ed `EXTEND` con
  ellissi e spline); con PS12, PT21 (`JOIN` degli archi della stessa ellisse)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0021](../../adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md)
  (Valutazione, «Dai file»; Decisione, punti 3, 6–8); `any_curve.hpp` da
  `toAnyCurve` e da `AnyCutterContact` alla fine; `intersection.hpp`
  (`intersectAlong`, `SkippedCutter`); `coincidence.hpp` (`onSameCircle`, la
  stessa regola delle tolleranze); `geom2d/src/any_pairs.hpp` (PS8)

## File

- `geom2d/src/any_curve_along.cpp` (nuovo: `intersectAlong` e `toAnyCurve`)
- `geom2d/src/same_ellipse.cpp` (nuovo: `onSameEllipse`)
- `tests/geom2d/any_intersect_along_test.cpp`, `tests/geom2d/same_ellipse_test.cpp`
  (nuovi)
- `tests/corpus/esegui/op_any_intersect_along.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS11a.txt` e `0.4-RS11b.txt`

Nessun `CMakeLists.txt`; `any_curve.cpp` e `any_pairs.*` di PS8 non si
toccano.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `any_curve.hpp`:

```cpp
[[nodiscard]] AnyCurve toAnyCurve(const Curve& curve);
struct AnyCutterContact { std::size_t cutter = 0; Contact contact; AnyPosition onCutter; };
struct AnyCut { Point2 point; AnyPosition onHost; std::vector<AnyCutterContact> cutters; };
struct AnyCutterOverlap { std::size_t cutter = 0; AnyOverlap overlap; };
struct AnyHostIntersections { std::vector<AnyCut> cuts; std::vector<AnyCutterOverlap> overlaps;
                              std::vector<SkippedCutter> skipped;
                              std::size_t omittedBeyondDomain = 0; };
[[nodiscard]] Result<AnyHostIntersections> intersectAlong(const AnyCurve& host,
    Extension hostExtension, std::span<const AnyCurve> cutters, Extension cutterExtension);
[[nodiscard]] Result<bool> onSameEllipse(const Ellipse& first, const Ellipse& second,
                                         const robust::TolerancePolicy& policy);
```

- **`toAnyCurve`**: la stessa alternativa con gli stessi `double`, senza
  controlli.
- **`intersectAlong`**: con sole curve di `curves.hpp`, `intersectAlong` di
  `intersection.hpp` bit per bit, con la stazione come parametro. Altrimenti
  ogni bordo con le coppie di PS8 (`any_pairs.hpp`), poi un ordine solo lungo
  l'ospite (prolungato: un arco d'ellisse con la sua ellisse, tagli `afterEnd`;
  una spline aperta con le sue semirette), e l'unione dei tagli: senza spline
  i punti esatti di bordi diversi che sono lo stesso punto si uniscono con un
  confronto esatto sulle forme di `any_pairs.hpp`; con una spline, un taglio
  per ogni passaggio dell'ospite (#344), e due punti dello stesso passaggio si
  uniscono a coppie con la fascia 2δ della coppia (#345). I bordi non validi
  vanno in `skipped` (dato i + 1).
- **`onSameEllipse`**: la regola dell'intestazione (ADR 0021, punto 8), ogni
  confronto con epsilon esatto e con `<=` (#346).

### Casi di verifica (per RS11a e RS11b)

| Dato | Forma in `ingresso` |
|---|---|
| ospite | una curva qualsiasi (forma di PS1), sotto la chiave `curva`, con `prolunga` |
| bordi | una lista di curve qualsiasi, sotto la chiave `taglienti`, con `prolunga_taglienti` |
| ellissi | `prima`, `seconda` (forma `ellisse` di PS1), con `unita_in_metri` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `anyIntersectAlong` | `curva`, `prolunga`, `taglienti`, `prolunga_taglienti` | `tagli` (lista di `{"punto", "sull_ospite", "taglienti"}`, ogni tagliente `{"tagliente", "contatto", "sul_tagliente"}`), `sovrapposizioni` (`{"tagliente", "intera", "da", "a"}`), `scartati` (`{"indice", "diagnosi"}`), `omessi_fuori_dominio`; oppure le proprietà `al_piu` e `contiene`; oppure `diagnosi` (`dato` 0) |
| `onSameEllipse` | `prima`, `seconda`, `unita_in_metri` | `risposta` (booleano), oppure `diagnosi` (`dato` 0 o 1) |

Le chiavi sono quelle di `intersectAlong` della 0.2 e di `onSameCircle`. Le
posizioni nella forma di PS1 (`posizione` e `parametro`). L'operazione chiama
anche `anyIntersect` (PS8) con ogni bordo da solo e fa fallire il caso se un
punto fuori dalla fascia non è fra i tagli (ADR 0021, «Proprietà»).

**RS11a** (fascia forte; punti esatti con l'aritmetica esatta come per l'ADR
0017, parametri con `decimal`) copre almeno:

- un'ellisse intera fra due linee: quattro tagli dall'inizio dell'ellisse
  (come T4 e T5 di `autocad-curve-modifica-2`, con dati scelti perché i punti
  siano esatti); un arco d'ellisse prolungato con tagli `afterEnd`;
- bordi diversi che passano per lo stesso punto esatto dell'ospite (una linea e
  un'ellisse, due ellissi): un taglio solo; a un ulp: due tagli;
- con una spline: due bordi a più di 2δ della coppia (due tagli); un ospite
  spline che passa due volte per lo stesso punto (due tagli, #344); tagli sulle
  semirette; un tratto in comune; dentro la fascia solo proprietà;
- un bordo non valido di ogni tipo (`scartati`, dato i + 1);
- `onSameEllipse`: la stessa ellisse con l'asse invertito; i quasi cerchi con
  gli assi diversi; centri e semiassi esattamente a epsilon (vero, #346) e un
  ulp oltre (falso).

**RS11b** (fascia leggera) copre almeno, dai file di AutoCAD (RS0), con le
curve di partenza dalle ricette e i dati del file come verità:

- T1–T4 di `autocad-curve-modifica` e T1–T5 di `autocad-curve-modifica-2`: i
  tagli dell'ospite, con il parametro nuovo dell'arco d'ellisse (T3: 1,159 e
  5,124) o della spline;
- X1–X4 di `autocad-curve-modifica` e X1–X3 di `autocad-curve-modifica-2`: i
  tagli dell'ospite prolungato (X3: il finale passa a 331,6°);
- J1 di `autocad-curve-modifica`, J1–J3 di `autocad-curve-modifica-2`:
  `onSameEllipse` vero per gli archi della stessa ellisse;
- con sole curve di oggi, un caso già obbligatorio di `intersectAlong` della
  0.2 ripetuto con lo stesso risultato;
- le diagnosi: ospite non valido (dato 0), ellissi non valide (dato 0 e 1).

## Regole della tappa che valgono qui

- **Contratto:** `any_curve.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Esatto dove lo era:** senza spline l'unione dei tagli è esatta; con una
  spline vale la fascia a coppie (#345), e nessun caso la impone.
- **Gli interni** di PS8 (`any_pairs.hpp`) e delle tappe 0.2 e 0.3 si usano
  senza cambiarli.
- **Determinismo** (ADR 0021, punto 9).
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `any_intersect_along_test.cpp`: con sole curve di oggi lo stesso risultato
  di `intersection.hpp`; ogni bordo da solo dà i punti di `intersect`; l'ordine
  lungo l'ospite; su dati generati in modo deterministico.
- `same_ellipse_test.cpp`: simmetria; la stessa ellisse con i parametri
  diversi; i casi al confine di epsilon.
- I casi di RS11a e RS11b passano.

## Fatto quando

- `toAnyCurve`, `intersectAlong` e `onSameEllipse` sono realizzate come
  dichiara `any_curve.hpp`.
- I casi di `[0.4-RS11a]` e `[0.4-RS11b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

T3 di `autocad-curve-modifica.dxf`: l'ellisse intera della ricetta (centro
(240, 40), asse (25, 0), rapporto 0,4) tagliata dalla linea (250, 20)–(250, 60);
nel file l'arco che resta va da 1,159279480727407 a 5,123905826452414 (entità
`90`):

```json
{ "versione": 1, "id": "tagli-t3-ellisse-linea", "componente": "geom2d",
  "ingresso": { "operazione": "anyIntersectAlong",
    "curva": { "ellisse": { "centro": [240, 40], "asse_maggiore": [25, 0],
                            "rapporto": 0.4, "parametro_iniziale": 0,
                            "parametro_finale": 0 } },
    "prolunga": "none",
    "taglienti": [ { "segmento": { "inizio": [250, 20], "fine": [250, 60] } } ],
    "prolunga_taglienti": "none" } }
```

L'ellisse intera si scrive con i due parametri uguali, come `ellipse.hpp` la
definisce senza dubbi; nel file le ellissi intere hanno 0 e
6,283185307179585, e la `provenienza` lo dice. Negli altri casi:
`onSameEllipse` per J1 di `autocad-curve-modifica-2`.

- **Strumenti:** le forme `curva qualsiasi` ed `ellisse` di PS1, in «Dipende
  da» di RS11a e RS11b; il validatore di `main`. Le fonti (DXF e ricette) le
  registra RS0.
- **Dipendenze:** PS8 (le coppie e `anyIntersect` per la proprietà dei bordi da
  soli).
- **Fonte:** `any_curve.hpp` e ADR 0021 («Dai file», «I casi della
  richiesta»).
- **Regole già scritte:** l'unione a coppie (#345), i passaggi (#344),
  `onSameEllipse` con `<=` (#346); la regola delle tolleranze (ADR 0009).
- **Risposte condivise:** nessuna. Con sole curve di oggi `intersectAlong`
  ripete `intersection.hpp` senza cambiare nessun caso; RT18 e RT21 di
  Tecnigrafo nascono dopo, con il sottomodulo a questo pacchetto o dopo.
