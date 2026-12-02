# [0.4-PS8] `geom2d`: `intersect` di curve qualsiasi

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #385
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** issue `[0.4-RS8a]` (#383), agente codex, fascia forte;
  `[0.4-RS8b]` (#384), agente codex, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/any_curve.hpp`
  (`AnyCurve`, `AnyPosition`, `AnyIntersectionPoint`, `AnyOverlapEnd`,
  `AnyOverlap`, `AnyIntersections`, `intersect`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS2
  (#371), PS3 (#372), PS4 (#373); RS8a (#383), RS8b (#384)
- **Sblocca in Tecnigrafo:** PT13 (snap *Intersezione* sulla spline); con PS11,
  PT18; con PS16, PT20
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0021](../../adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md)
  (Valutazione; Decisione, punti 2–5, 7 e 9); `any_curve.hpp` fino a
  `intersect`; `intersection.hpp` e `ellipse.hpp` (`intersect`: le risposte bit
  per bit); `geom2d/src/spline_meaning.hpp` (PS2), `bernstein.hpp` (PS3),
  `curve_pair.hpp` (PS4); gli interni della 0.3 `ellipse_meaning.hpp` ed
  `ellipse_conic.hpp` (l'equazione implicita dell'ellisse)

## File

- `geom2d/src/any_curve.cpp` (nuovo: `intersect` e lo smistamento delle coppie)
- `geom2d/src/any_pairs.hpp`, `geom2d/src/any_pairs.cpp` (nuovi, interni: le
  coppie con le loro forme esatte, che PS11 e PS16 usano)
- `geom2d/src/spline_pairs.cpp` (nuovo: una spline con una curva di oggi o
  un'ellisse, e due spline)
- `tests/geom2d/any_intersect_test.cpp` (nuovo)
- `tests/corpus/esegui/op_any_intersect.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS8a.txt` e `0.4-RS8b.txt`

Nessun `CMakeLists.txt`. `tests/geom2d/any_curve_contract_test.cpp` non si
tocca.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `any_curve.hpp`:

```cpp
using AnyCurve = std::variant<Segment, Arc, Circle, PolylineSegment, Ellipse, Spline>;
struct AnyPosition { Location location = Location::inside; double parameter = 0.0; };
struct AnyIntersectionPoint { Point2 point; Contact contact; AnyPosition onFirst;
                              AnyPosition onSecond; };
struct AnyOverlapEnd { Point2 point; AnyPosition onFirst; AnyPosition onSecond; };
struct AnyOverlap { bool whole = false; AnyOverlapEnd from; AnyOverlapEnd to; };
struct AnyIntersections { std::vector<AnyIntersectionPoint> points;
                          std::vector<AnyOverlap> overlaps;
                          std::size_t omittedBeyondDomain = 0; };
[[nodiscard]] Result<AnyIntersections> intersect(const AnyCurve& first, Extension firstExtension,
                                                 const AnyCurve& second, Extension secondExtension);
```

- **Due curve di `curves.hpp`:** `intersect` di `intersection.hpp`, bit per
  bit, con la stazione come parametro.
- **Un'ellisse con una curva di oggi o con un'altra ellisse:** `intersect` di
  `ellipse.hpp`, bit per bit, con il parametro aggiunto (`robust::atan2` di
  F⁻¹(p − centro), in [0, `kFullTurn`)); con l'ellisse seconda, gli stessi punti
  scambiati, nell'ordine esatto lungo la prima.
- **Con una spline**, la fascia dell'intestazione (#342, #343, #344): una
  spline con una retta, un cerchio o un'ellisse è un polinomio di Bernstein
  per arco (l'equazione implicita dell'altra curva calcolata sulla spline),
  con le radici di PS3 e la posizione sull'altra curva; due spline con il
  risolutore di PS4. Le parti vicine danno un incrocio, un contatto a uno
  spigolo, un tratto in comune, o, dentro la fascia, punti liberi; i tratti in
  comune si cercano con ogni tipo di curva (una spline razionale di grado 2 può
  essere un arco). Le semirette del prolungamento sono rette (PS2), e un
  tratto in comune che correrebbe all'infinito si ferma ai limiti del dominio.
  Scambiare gli ingressi dà gli stessi punti con gli stessi bit (#342).
- **Gli esiti non risolti di PS3 e PS4** (intervalli e celle non risolte) non
  sono zone vicine: si trattano come dice la scheda di [PS4](PS4-due-curve.md)
  («le celle non risolte, a valle»), senza allargare la fascia.
- **`any_pairs.hpp`** (interno): le coppie con i loro risultati, e per le
  coppie senza spline i punti esatti (le forme della 0.2 e della 0.3), così
  PS11 unisce i tagli di bordi diversi con un confronto esatto e PS16 prende i
  candidati della regola 2.

Se il pacchetto supera la misura, la coppia di due spline si scrive prima come
funzione interna, in un pacchetto a sé fra PS4 e PS8 con i suoi test di unità,
così `intersect` resta completa in un pacchetto solo (riga in «Modifiche al
piano»).

### Casi di verifica (per RS8a e RS8b)

| Dato | Forma in `ingresso` |
|---|---|
| curve | due curve qualsiasi (forma di PS1), sotto le chiavi `prima` e `seconda` |
| prolungamento | `prolunga_prima`, `prolunga_seconda`: `"none"` o `"extended"` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `anyIntersect` | `prima`, `prolunga_prima`, `seconda`, `prolunga_seconda` | `punti` (lista di `{"punto", "contatto", "sulla_prima", "sulla_seconda"}`, con le posizioni nella forma di PS1), `sovrapposizioni` (lista di `{"intera", "da", "a"}`, ogni estremo `{"punto", "sulla_prima", "sulla_seconda"}`), `omessi_fuori_dominio` (intero esatto); oppure le proprietà `al_piu` e `contiene`; oppure `diagnosi` (`dato` 0 o 1) |

Le chiavi sono quelle dell'operazione `intersect` della 0.2. L'operazione
chiama anche la funzione con gli ingressi scambiati e fa fallire il caso se i
punti fuori dalla fascia cambiano (#342). Le proprietà, per i casi nella
fascia: `al_piu` è il numero massimo dei punti; `contiene` è un punto con una
tolleranza, e uno dei punti restituiti gli deve stare vicino (lo snap prende il
punto vicino al cursore); con una spline, l'operazione controlla sempre che
`pointAt` dei parametri sulla spline stia entro l'errore dal punto. Errori:
`kRelativePointError` senza spline, `kRelativeNearestError · max(N, |p|)` con
una spline.

**RS8a** (fascia forte; punti e parametri con `decimal` a molte cifre o
`mpmath` se c'è, confrontati con la tolleranza dell'errore garantito) copre
almeno:

- una spline con un segmento, un arco, un cerchio, un pezzo di polilinea e
  un'ellisse: incroci netti, anche a un nodo e agli estremi; quasi tangenze a
  2δ fuori dalla fascia (nessun punto o due incroci); tangenze (proprietà);
- uno spigolo della spline sull'altra curva: incrocio quando i due rami stanno
  dai due lati, contatto quando stanno dallo stesso (#343);
- tratti in comune: una spline razionale di grado 2 che è un arco, con il suo
  cerchio; una spline con un tratto diritto su un segmento; due chiuse uguali
  (`intera`); due spline con un tratto in comune;
- una spline che passa due volte per lo stesso punto di un'altra curva: due
  punti (#344);
- il prolungamento: punti sulle semirette (`beforeStart`, `afterEnd`, con il
  parametro di `part`), un tratto in comune su una semiretta che si ferma ai
  limiti del dominio;
- due spline che si incrociano più volte; alle scale dell'ADR 0009.

**RS8b** (fascia leggera) copre almeno:

- dai file di AutoCAD (RS0): `_int` di SX e SR con linea, arco, cerchio,
  ellisse, polilinea e spline, e di due chiuse (`autocad-spline-snap`, punti
  delle `LINE` come verità entro 5e-4, con `contiene`); i punti di T2 e T4 di
  `autocad-curve-modifica` e di T1 e T2 di `autocad-curve-modifica-2` (dove la
  curva tagliata finisce), con le curve di partenza dalle ricette;
- coppie senza spline, che ripetono un caso già obbligatorio di `intersect`
  della 0.2 o di `ellipseIntersect` della 0.3 con lo stesso risultato e il
  parametro (T3 di `autocad-curve-modifica`: un'ellisse e una linea);
- le diagnosi: prima curva non valida (dato 0), seconda (dato 1), di ogni tipo.

## Regole della tappa che valgono qui

- **Contratto:** `any_curve.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Esatto dove lo era:** senza spline le decisioni restano quelle esatte della
  0.2 e della 0.3, bit per bit; con una spline vale la fascia (ADR 0019, punto
  4; ADR 0021, punto 5), e nessun caso la impone.
- **Gli interni** di PS2, PS3, PS4 e delle tappe 0.2 e 0.3 si usano senza
  cambiarli.
- **Determinismo** (ADR 0021, punto 9): calcolo nei `.cpp`; nessuna
  trigonometria oltre `robust::atan2` per il parametro dell'ellisse.
- **Interfaccia interna:** `any_pairs.hpp` la usano PS11 e PS16. Scrivila
  completa e documentata.
- File comuni: nessuno. `intersectAlong`, `toAnyCurve` e `onSameEllipse` sono di
  PS11, in file suoi. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `any_intersect_test.cpp`: due curve di oggi e un'ellisse con una curva danno
  bit per bit i risultati di `intersection.hpp` e `ellipse.hpp`; lo scambio
  degli ingressi dà gli stessi punti; i punti restituiti stanno entro l'errore
  da tutte e due le curve (ADR 0021, «Proprietà»); su dati generati in modo
  deterministico.
- I casi di RS8a e RS8b passano.

## Fatto quando

- `intersect` è realizzata come dichiara `any_curve.hpp` per ogni coppia di
  tipi; `any_pairs.hpp` è documentata per PS11 e PS16.
- I casi di `[0.4-RS8a]` e `[0.4-RS8b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

T2 di `autocad-curve-modifica.dxf`: la linea della ricetta (133, 15)–(133, 65)
tagliata dalla spline `8E`; AutoCAD la ferma in (133; 38,05390875691637),
fine della `LINE` `8F`:

```json
{ "versione": 1, "id": "intersezione-t2-spline-linea", "componente": "geom2d",
  "ingresso": { "operazione": "anyIntersect",
    "prima": { "spline": { "grado": 3,
      "nodi": [0, 0, 0, 0, 29.1547594742265, 54.1547594742265, 83.309518948453,
               114.196409371414, 114.196409371414, 114.196409371414, 114.196409371414],
      "punti_di_controllo": [[110.0, 25.0], [114.709024492905, 39.35492833566745],
        [123.4560041754831, 66.0191061682803], [141.5453040797814, 11.15443612628055],
        [155.271438858205, 73.85358653662855], [164.9969563739527, 43.57568941357765],
        [170.0, 28.0]] } },
    "prolunga_prima": "none",
    "seconda": { "segmento": { "inizio": [133, 15], "fine": [133, 65] } },
    "prolunga_seconda": "none" } }
```

Negli altri casi: lo stesso con gli ingressi scambiati; `_int` di SX con una
linea (`autocad-spline-snap`).

- **Strumenti:** la forma `curva qualsiasi` di PS1, in «Dipende da» di RS8a e
  RS8b; il validatore di `main`. Le fonti (DXF e ricette) le registra RS0.
- **Dipendenze:** PS2 (il significato e `pointAt` per le proprietà), PS3 (le
  radici), PS4 (due spline).
- **Fonte:** `any_curve.hpp` e ADR 0021; `intersection.hpp` ed `ellipse.hpp`
  per le coppie senza spline.
- **Regole già scritte:** la fascia di `intersect` (#342 simmetrica, #343
  spigoli, #344 passaggi); `kRelativeNearestError`; i limiti del dominio di un
  tratto in comune.
- **Risposte condivise:** nessuna. `intersect` su `AnyCurve` è nuova; con due
  curve di oggi ripete `intersection.hpp` senza cambiare nessun caso esistente.
  RT13 e RT18 di Tecnigrafo nascono dopo, con il sottomodulo a questo pacchetto
  (o a PS11) o dopo.
