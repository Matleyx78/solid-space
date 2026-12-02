# [0.4-PS15] `geom2d`: `offsetCurve` di ellissi e spline

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #405
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sulla regola 2 (le code) e sugli spigoli
- **Riferimenti:** issue `[0.4-RS15a]` (#402), agente claude, fascia forte;
  `[0.4-RS15b]` (#403), agente claude, fascia forte; `[0.4-RS15c]` (#404),
  agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/free_offset.hpp`
  (`kRelativeOffsetSplineTolerance`, `kMaxOffsetControlPoints`, `SplineOffset`,
  le due `offsetCurve`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS4
  (#373), PS6 (#379), PS7 (#382), PS14 (#401); RS15a (#402), RS15b (#403),
  RS15c (#404)
- **Sblocca in Tecnigrafo:** PT19 (`OFFSET` di ellissi e spline)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0022](../../adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md)
  (Valutazione, «Dai file»; Decisione, punti 2–6, 9); `free_offset.hpp` per
  intero; `offset.hpp` (`OffsetOutcome`, il verso della distanza);
  `geom2d/src/spline_meaning.hpp` (PS2), `curve_pair.hpp` (PS4),
  `cubic_approximation.hpp` (PS14); l'interno della 0.3 `ellipse_meaning.hpp`;
  la scheda sorella [PS14](PS14-approssimazione.md)

## File

- `geom2d/src/free_offset.cpp` (nuovo)
- `tests/geom2d/free_offset_test.cpp` (nuovo)
- `tests/corpus/esegui/op_free_offset.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS15a.txt`, `0.4-RS15b.txt` e
  `0.4-RS15c.txt`

Nessun `CMakeLists.txt`; `cubic_approximation.*` di PS14 non si tocca.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `free_offset.hpp`:

```cpp
inline constexpr double kRelativeOffsetSplineTolerance = 0x1p-16;
inline constexpr std::size_t kMaxOffsetControlPoints = 4096;
struct SplineOffset { OffsetOutcome outcome = OffsetOutcome::vanished;
                      std::vector<Spline> pieces; };
[[nodiscard]] Result<SplineOffset> offsetCurve(const Ellipse& ellipse, double distance);
[[nodiscard]] Result<SplineOffset> offsetCurve(const Spline& spline, double distance);
```

- **La parallela grezza** (regola 1): C(t) + d · n(t), con la normale a
  sinistra; a uno spigolo di una spline (nodo ripetuto o cuspide dentro un
  arco, #348) l'arco di raggio |d| attorno allo spigolo, e alla cuspide la
  calotta; niente agli estremi di una curva aperta. Le valutazioni con errore
  garantito vengono da PS2 (spline) e dalla mappa F della 0.3 (ellisse).
- **I pezzi** (regola 2): si toglie ciò che sta più vicino di |d| alla curva;
  i confini dei pezzi stanno dove la parallela grezza si incrocia o si tocca
  (con il risolutore di PS4 sulla parallela grezza contro se stessa) o dove la
  sua distanza dalla curva scende sotto |d|; ogni parte connessa che resta è un
  pezzo, in ordine lungo la sorgente, quello che passa per l'inizio di una
  chiusa per ultimo. Con la fascia di #347: libera solo dove l'intestazione lo
  dice, la parallela regolare mai.
- **Gli esiti non risolti di PS3 e PS4** (intervalli e celle non risolte) non
  sono zone vicine: si trattano come dice la scheda di [PS4](PS4-due-curve.md)
  («le celle non risolte, a valle»), senza allargare la fascia.
- **Ogni pezzo** passa a PS14 con T = 2^-16 · S (S il maggiore fra |d| e il
  lato più lungo di `bounds` della curva, PS6, o dell'ingombro dell'ellisse);
  chiuso quando la sorgente è chiusa e non si toglie niente.
- **Gli esiti**: `done`, `vanished`, `failed` (distanza zero, oltre il tetto);
  il dominio dei pezzi deciso sui pezzi esatti (#349).

### Casi di verifica (per RS15a, RS15b e RS15c)

| Dato | Forma in `ingresso` |
|---|---|
| curva | un'ellisse (chiave `ellisse`) o una spline (chiave `spline`), forme di PS1 |
| distanza | un numero, sotto la chiave `distanza` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `freeOffsetCurve` | `ellisse` o `spline`, `distanza` | `esito` (nome di `OffsetOutcome`), `pezzi` (lista, in ordine), facoltativo `come_insieme` (booleano); oppure `diagnosi` (`dato` 0 o 1) |

Ogni elemento di `pezzi`: `chiuso` (booleano), `inizio`, `fine` (punti, entro
`kRelativeNearestError · max(N, |p|)`), `al_piu_punti_di_controllo` (intero) e
`campioni` (punti del pezzo esatto). I pezzi si confrontano **in ordine**,
l'ordine che il contratto promette (lungo la sorgente dal suo inizio, quello
che passa per l'inizio di una chiusa per ultimo); solo con `come_insieme` vero
l'operazione li accoppia dagli estremi senza guardare l'ordine, e il caso lo
usa solo dove la verità è un file di AutoCAD che scrive i pezzi in un altro
ordine (O5: l'ADR 0022, punto 11, non promette l'ordine di AutoCAD). In ogni
caso l'operazione controlla grado 3, nessun peso e nodi agganciati, e che ogni
campione stia entro T dal pezzo restituito (`nearest`, PS7); la distanza
nell'altro verso la provano i test di unità.

**RS15a** (fascia forte; la parallela esatta a molte cifre, `mpmath` se c'è o
`decimal`, con i campioni fitti e la stima della loro spaziatura nella
`provenienza`) copre almeno:

- ellissi di rapporto 1, 0,4 e 0,01, intere e archi, fuori e dentro sotto il
  raggio di curvatura minimo; la chiusa che parte dalla parallela dell'inizio;
- spline aperte, chiuse, razionali, di grado 1 (gli archi agli spigoli), 2 e
  10; con uno spigolo di *Kink*; con una cuspide dentro un arco (la calotta,
  #348);
- `failed` per la distanza zero; alle scale dell'ADR 0009.

**RS15b** (fascia forte) copre almeno:

- le code: un'ellisse verso l'interno oltre il raggio di curvatura minimo e
  sotto il semiasse minore (due pezzi aperti, come O5), al semiasse minore e
  oltre (`vanished`); una spline con un cappio nella parallela grezza;
- O5 di `autocad-curve-modifica-2` (RS0): i due pezzi con `come_insieme`
  (AutoCAD scrive prima quello sotto), con i punti dove la parallela grezza si
  incrocia, (303,7023; 220,7) e (337,0977; 220,7), come estremi;
- l'ordine, in casi calcolati in modo indipendente e lontani dalla fascia,
  senza `come_insieme`: la stessa ellisse di O5 con `parametro_iniziale` e
  `parametro_finale` uguali a π/2 (l'inizio sul pezzo sopra, che passa per
  l'inizio e va per ultimo: prima il pezzo sotto); una spline aperta con due
  cappi nella parallela grezza (tre pezzi in ordine lungo la sorgente);
- `failed` oltre il tetto: una spline di grado 1 a zig-zag con almeno 8200
  vertici, con gli spigoli che girano a sinistra e a destra alternati, e una
  distanza piccola rispetto ai lati; la `provenienza` dimostra che ogni
  spline cubica entro T ne chiede più di 4096 punti di controllo (per esempio:
  la parallela cambia verso di curvatura a ogni spigolo, ogni arco di Bézier
  cubico ha al più due flessi, quindi servono più di 4096 archi). Se la prova
  non sta in poche righe, il caso non si scrive e lo dice la pull request: il
  tetto lo provano allora i test di unità di PS14, con un tetto più piccolo;
- dentro la fascia della regola 2 (#347) solo le proprietà; il dominio dei
  pezzi (#349) solo fuori dalla sua fascia.

**RS15c** (fascia leggera) copre almeno, dai file di AutoCAD (RS0):

- O1–O3 di `autocad-curve-modifica` e O1–O4 di `autocad-curve-modifica-2`: un
  pezzo, chiuso per O1 dei due file, con `al_piu_punti_di_controllo` 1,5 volte
  quelli di AutoCAD (O1 di `autocad-curve-modifica`: 96) e i campioni della
  parallela esatta; la distanza dalla spline di AutoCAD nella `descrizione`
  (circa 1e-3, non garantita);
- le diagnosi: curva non valida (dato 0), distanza NaN e oltre
  `kMaxCoordinate` (dato 1).

## Regole della tappa che valgono qui

- **Contratto:** `free_offset.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **La fascia** (ADR 0022, punto 4; #347): solo dove la dice l'intestazione;
  nessun caso la impone.
- **Gli interni** di PS2, PS4, PS14 e della 0.3 e le funzioni pubbliche di PS6
  si usano senza cambiarli.
- **Determinismo** (ADR 0022, punto 9): trigonometria solo con `robust`.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `free_offset_test.cpp`: ogni punto di un pezzo sta a |d| ± T dalla curva (ADR
  0022, «Proprietà»), con una griglia fitta di parametri e la distanza calcolata
  a parte; i pezzi in ordine lungo la sorgente; la stessa parallela per una
  spline e per la stessa curva con i nodi riparametrizzati (uno spigolo non
  dipende dai parametri); su dati generati in modo deterministico.
- I casi di RS15a, RS15b e RS15c passano.

## Fatto quando

- Le due `offsetCurve` sono realizzate come dichiara `free_offset.hpp`.
- I casi di `[0.4-RS15a]`, `[0.4-RS15b]` e `[0.4-RS15c]` passano e i loro file
  sono cancellati da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

O1 di `autocad-curve-modifica.dxf`: l'ellisse intera `9C` a 3,7 verso
l'esterno (a destra della curva, che gira in senso antiorario: distanza
negativa); AutoCAD scrive una spline chiusa di 64 punti di controllo (entità
`C9`, `70` 9):

```json
{ "versione": 1, "id": "parallela-o1-ellisse-fuori", "componente": "geom2d",
  "ingresso": { "operazione": "freeOffsetCurve",
    "ellisse": { "centro": [40, 200], "asse_maggiore": [25, 0], "rapporto": 0.4,
                 "parametro_iniziale": 0, "parametro_finale": 0 },
    "distanza": -3.7 } }
```

`atteso`: `done`, un pezzo chiuso, al più 96 punti di controllo, i campioni
della parallela esatta. Negli altri casi: O5 di `autocad-curve-modifica-2`
(due pezzi).

- **Strumenti:** le forme `ellisse` e `spline` di PS1, in «Dipende da» dei tre
  RS; il validatore di `main`. Le fonti le registra RS0.
- **Dipendenze:** PS14 (l'approssimazione), PS4 (gli autoincroci), PS6
  (`bounds` per S), PS7 (`nearest` per i campioni).
- **Fonte:** `free_offset.hpp` e ADR 0022 (O1–O5 dei file).
- **Regole già scritte:** T = 2^-16 · S, il tetto, la regola 2 con la sua
  fascia (#347), le cuspidi (#348), il dominio dei pezzi (#349).
- **Risposte condivise:** nessuna. Funzioni nuove: la parallela delle curve di
  `curves.hpp` resta `offset.hpp` e nessun caso cambia; RT19 di Tecnigrafo
  nasce dopo, con il sottomodulo a questo pacchetto.
