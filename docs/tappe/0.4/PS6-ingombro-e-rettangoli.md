# [0.4-PS6] `geom2d`: ingombro e rettangoli della spline

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #379
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sulla fascia dei rettangoli e sull'ingombro verso l'esterno
- **Riferimenti:** issue `[0.4-RS6a]` (#377), agente claude, fascia forte;
  `[0.4-RS6b]` (#378), agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/spline.hpp` (`AxisBox`,
  `bounds`, `meetsRectangle`, `withinRectangle`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS2
  (#371), PS3 (#372); RS6a (#377), RS6b (#378)
- **Sblocca in Tecnigrafo:** PT13 (finestra e attraversamento, con la finestra
  che contiene sulla curva e non sui punti di controllo); con PS12, PT15
  (*Polyline*)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0019](../../adr/0019-spline-nel-piano.md) (Decisione,
  punti 4 e 6; «I casi della richiesta», la finestra); `spline.hpp`, da
  `AxisBox` a `withinRectangle`; `geom2d/src/spline_meaning.hpp` (PS2) e
  `geom2d/src/bernstein.hpp` (PS3); come esempio, `meetsRectangle`
  dell'ellisse in `geom2d/src/ellipse.cpp`

## File

- `geom2d/src/spline_box.cpp` (nuovo)
- `tests/geom2d/spline_box_test.cpp` (nuovo)
- `tests/corpus/esegui/op_spline_box.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS6a.txt` e `0.4-RS6b.txt`

Nessun `CMakeLists.txt`.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `spline.hpp`:

```cpp
struct AxisBox { Point2 min; Point2 max; };
[[nodiscard]] Result<AxisBox> bounds(const Spline& spline);
[[nodiscard]] Result<bool> meetsRectangle(const Spline& spline, Point2 corner,
                                          Point2 oppositeCorner);
[[nodiscard]] Result<bool> withinRectangle(const Spline& spline, Point2 corner,
                                           Point2 oppositeCorner);
```

- **`bounds`**: gli estremi della curva (non dei punti di controllo), cioè gli
  estremi della spline, gli spigoli e le radici delle derivate di x(u) e y(u)
  su ogni arco, isolate con PS3; ogni lato arrotondato verso l'esterno entro
  `kRelativePointError` · M.
- **`meetsRectangle`** e **`withinRectangle`**: con la fascia dell'intestazione
  (δ = `kRelativeSplineBand` · N, con N la grandezza della spline e degli
  angoli). Fuori dalla fascia la risposta è quella esatta: un punto della
  curva dentro il rettangolo più in là di δ dal bordo, un punto fuori più in là
  di δ, oppure nessun punto entro δ. I lati del rettangolo si incontrano con le
  radici di x(u) − c e y(u) − c (PS3); dentro la fascia la scelta è libera,
  deterministica. `withinRectangle` concorda con `bounds` fuori dalla fascia.
- **Gli intervalli non risolti di PS3** non sono gruppi: si trattano come
  dice la scheda di [PS4](PS4-due-curve.md) («le celle non risolte, a valle»),
  senza allargare la fascia.
- Il controllo dei dati è quello di PS2, poi gli angoli (dato 1 e 2).

### Casi di verifica (per RS6a e RS6b)

| Dato | Forma in `ingresso` |
|---|---|
| spline | la forma di PS1, sotto la chiave `spline` |
| angoli | punti, sotto le chiavi `angolo` e `angolo_opposto` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `splineBounds` | `spline` | `minimo`, `massimo` (punti: il valore è l'estremo esatto della curva, la tolleranza l'errore dichiarato), oppure `diagnosi` (`dato` 0) |
| `splineMeetsRectangle` | `spline`, `angolo`, `angolo_opposto` | `incontra` (booleano), oppure `diagnosi` (`dato` 0, 1 o 2) |
| `splineWithinRectangle` | come sopra | `contiene` (booleano), oppure `diagnosi` |

L'operazione `splineBounds` controlla anche il verso: ogni lato restituito sta
dalla parte esterna del valore scritto (con un ulp di gioco per
l'arrotondamento del valore). Le operazioni dei rettangoli chiamano anche la
funzione con gli angoli scambiati e fanno fallire il caso se la risposta
cambia. Un caso dentro la fascia non si scrive: la risposta lì è libera.

**RS6a** (fascia forte; estremi esatti come radici, con `decimal` a molte
cifre) copre almeno:

- `bounds` con i punti di controllo fuori dalla curva, estremi dentro un arco,
  a uno spigolo, a un nodo; razionali con pesi molto diversi; nodi non
  agganciati;
- rettangoli tangenti alla curva, con il lato più in là di 2δ dentro e fuori;
  ridotti a un segmento che taglia e a uno che passa a 2δ; la curva dentro con
  i punti di controllo fuori (`withinRectangle` vero, `meetsRectangle` vero,
  ADR 0019, «I casi della richiesta»); il rettangolo sulla parte di piano dentro
  un'ansa senza toccare la curva;
- alle scale dell'ADR 0009.

**RS6b** (fascia leggera) copre almeno:

- `bounds` delle spline dei file di AutoCAD (RS0: V2, V3, V10, VC di
  `autocad-spline-vertici`, R1–R4 di `autocad-spline-razionali`, C1–C5 di
  `autocad-spline-cv-a-mano`), con gli estremi calcolati in modo indipendente;
- rettangoli ordinari su quelle spline: che tagliano, che contengono, interni
  senza tocco, lontani;
- le diagnosi: spline non valida (dato 0), angoli NaN e oltre `kMaxCoordinate`
  (dato 1 e 2).

## Regole della tappa che valgono qui

- **Contratto:** `spline.hpp` non cambia, commenti compresi. Se qualcosa manca
  o non torna, fermati come dice AGENTS.md.
- **La fascia** (ADR 0019, punto 4): solo dove la dice l'intestazione; fuori,
  la risposta esatta. Un rettangolo che è un punto della curva sta dentro la
  fascia: nessun caso lo impone.
- **Gli interni** di PS2 e PS3 si usano senza cambiarli.
- **Determinismo** (ADR 0019, punto 10): calcolo nei `.cpp`, nessuna
  trigonometria.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `spline_box_test.cpp`: `bounds` contiene i punti di `pointAt` su una griglia
  e ogni lato tocca la curva entro l'errore; `withinRectangle` vero sul
  rettangolo di `bounds` allargato di più di 2δ su ogni lato (sul rettangolo di
  `bounds` così com'è la curva sta entro δ dal bordo, dove la risposta è libera:
  nessun test la impone);
  `meetsRectangle` coerente con i punti della curva su dati generati in modo
  deterministico (fuori dalla fascia); angoli scambiati.
- I casi di RS6a e RS6b passano.

## Fatto quando

- `bounds`, `meetsRectangle` e `withinRectangle` sono realizzate come dichiara
  `spline.hpp`.
- I casi di `[0.4-RS6a]` e `[0.4-RS6b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

V3 di `autocad-spline-vertici.dxf` (entità `C5`) con una finestra che contiene
la curva e lascia fuori il secondo punto di controllo (24,3; 72,4), che la curva
non raggiunge:

```json
{ "versione": 1, "id": "spline-finestra-v3-punti-di-controllo-fuori",
  "componente": "geom2d",
  "ingresso": { "operazione": "splineWithinRectangle",
    "spline": { "grado": 3, "nodi": [0, 0, 0, 0, 1, 2, 2, 2, 2],
                "punti_di_controllo": [[11.9, 53.6], [24.3, 72.4], [39.1, 57.2],
                                       [53.6, 75.8], [68.2, 52.9]] },
    "angolo": [11, 52], "angolo_opposto": [69, 70] } }
```

Chi scrive il caso controlla, con gli estremi esatti, che la curva stia sotto
y = 70 più in là di 2δ e che il punto di controllo resti fuori (se no, sceglie
un altro lato). Negli altri casi: `splineBounds` della stessa spline.

- **Strumenti:** la forma `spline` di PS1, in «Dipende da» di RS6a e RS6b; il
  validatore di `main`. Le fonti le registra RS0.
- **Dipendenze:** PS2 (il significato), PS3 (le radici).
- **Fonte:** `spline.hpp` e ADR 0019 (la finestra sulla curva, non
  sull'inviluppo dei punti di controllo).
- **Regole già scritte:** la fascia di `meetsRectangle` e `withinRectangle`
  nell'intestazione; `kRelativePointError` per `bounds`.
- **Risposte condivise:** nessuna. Funzioni nuove; la finestra di Tecnigrafo
  cambia (ADR 0059 di Tecnigrafo, punto 3: niente più inviluppo dei punti di
  controllo) solo con PT13, che porta il sottomodulo a questo pacchetto.
