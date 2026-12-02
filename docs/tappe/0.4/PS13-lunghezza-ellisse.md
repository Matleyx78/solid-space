# [0.4-PS13] `geom2d`: lunghezza, punto a una distanza e area dell'ellisse

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #400
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sulla garanzia dell'errore e sulle distanze negative
- **Riferimenti:** issue `[0.4-RS13a]` (#398), agente claude, fascia forte;
  `[0.4-RS13b]` (#399), agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/arc_length.hpp`
  (`kRelativeLengthError`, `kRelativeAreaError`, `MeasuredFrom`,
  `EllipseStation`; `length`, `pointAtDistance` e `area` per `Ellipse`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS1
  (#368), per `readMeasuredFrom`; RS13a (#398), RS13b (#399)
- **Sblocca in Tecnigrafo:** con PS9, PT22 (`LENGTHEN` sugli archi d'ellisse) e
  PT23 (lunghezza e area dell'ellisse nel pannello)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0020](../../adr/0020-lunghezza-ellisse-e-spline.md)
  (Valutazione; Decisione, punti 2, 3, 5–7); `arc_length.hpp`, le dichiarazioni
  per `Ellipse` e le costanti; `ellipse.hpp` (la mappa F, D0 e D1, i
  parametri); l'interno della 0.3 `geom2d/src/ellipse_meaning.hpp`; la scheda
  sorella [PS9](PS9-lunghezza-spline.md) (le stesse funzioni per la spline, in
  un file suo)

## File

- `geom2d/src/arc_length_ellipse.cpp` (nuovo)
- `tests/geom2d/arc_length_ellipse_test.cpp` (nuovo)
- `tests/corpus/esegui/op_arc_length_ellipse.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS13a.txt` e `0.4-RS13b.txt`

Nessun `CMakeLists.txt`. Le funzioni per `Spline` sono di PS9, in
`arc_length_spline.cpp`; `MeasuredFrom` è dichiarato nell'intestazione e non
chiede codice.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `arc_length.hpp`:

```cpp
struct EllipseStation { Point2 point; double parameter = 0.0;
                        Location location = Location::inside; };
[[nodiscard]] Result<double> length(const Ellipse& ellipse);
[[nodiscard]] Result<EllipseStation> pointAtDistance(const Ellipse& ellipse, MeasuredFrom from,
                                                     double distance);
[[nodiscard]] Result<double> area(const Ellipse& ellipse);
```

- **`length`**: la lunghezza dell'ellisse o dell'arco com'è, entro
  `kRelativeLengthError` · max(M, L): l'integrale ellittico, con la media
  aritmetico-geometrica di Gauss o la quadratura (ADR 0020, Valutazione), con
  l'errore garantito scritto accanto al codice.
- **`pointAtDistance`**: da uno dei due estremi, verso l'interno per una
  distanza positiva e verso l'esterno lungo l'ellisse per una negativa, anche
  oltre un giro; il punto, il parametro in [0, `kFullTurn`) (quello che
  `LENGTHEN` scrive, con `robust::atan2` dove serve) e la `Location`, libera
  vicino a un estremo (fascia dell'errore della lunghezza); il giro intero
  (#341) come dice l'intestazione.
- **`area`**: π · a · b per l'ellisse intera, la regione fra l'arco e la corda
  per un arco, entro `kRelativeAreaError` · M².
- Estremi dell'ellisse e parametri con `robust::sinCos` e `robust::atan2`
  (ADR 0020, punto 6); nodi e pesi di una quadratura, se la usi, come costanti
  `double` scritte nel codice.

### Casi di verifica (per RS13a e RS13b)

| Dato | Forma in `ingresso` |
|---|---|
| ellisse | la forma `ellisse` di PS1 (`readEllipse`), sotto la chiave `ellisse` |
| estremo | `da`: `"start"` o `"end"` (forma di PS1, `readMeasuredFrom`) |
| distanza | un numero, sotto la chiave `distanza` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `ellipseLength` | `ellisse` | `lunghezza`, oppure `diagnosi` (`dato` 0) |
| `ellipsePointAtDistance` | `ellisse`, `da`, `distanza` | `punto`, `parametro`, `posizione` (nome di `Location`), oppure `diagnosi` (`dato` 0 o 1) |
| `ellipseArea` | `ellisse` | `area`, oppure `diagnosi` (`dato` 0) |

Tolleranze: lunghezza `kRelativeLengthError · max(M, L)`; parametro
`kRelativeLengthError` radianti più quello che l'errore della lunghezza
sposta; punto `kRelativePointError` più lo stesso spostamento; area
`kRelativeAreaError · M²`. Per i valori di AutoCAD, la tolleranza delle quattro
cifre (5e-5). `posizione` si scrive solo lontano dagli estremi (fascia).

**RS13a** (fascia forte; integrali ellittici a molte cifre, con `mpmath` se c'è
o con la media aritmetico-geometrica in `decimal`) copre almeno:

- lunghezze note: l'ellisse di semiassi 2 e 1, un cerchio come ellisse di
  rapporto 1 (2π r), un arco di un quarto; rapporti 0,4 e 0,01; assi ruotati;
  alle scale dell'ADR 0009;
- `pointAtDistance` dai due estremi, con distanze positive, negative (fuori
  dall'arco, lungo l'ellisse, `afterEnd` o `beforeStart` secondo l'estremo),
  più lunghe di un giro (un altro giro); nessun caso nella fascia del giro
  intero (#341) né nella fascia agli estremi;
- aree: π · a · b, il cerchio, il segmento ellittico fra arco e corda (con
  l'arco più lungo e più corto di mezza ellisse).

**RS13b** (fascia leggera) copre almeno, dai file di AutoCAD (RS0):

- le righe `Current length` di L3 (arco, 33.6047) e L8 (ellisse intera,
  72.4463) di `autocad-break-lengthen`, e quelle degli archi d'ellisse di
  `autocad-curve-modifica-3`;
- `LENGTHEN` *DElta* 4,2, *Percent* 117 e *Total* 47,3 sugli archi d'ellisse di
  `autocad-curve-modifica` (y 600–720), e *Total* oltre l'ellisse intera di
  `autocad-curve-modifica-3`: il parametro nuovo del file come verità del
  `parametro`, con la distanza che Tecnigrafo calcolerebbe (scritta nella
  `provenienza`);
- le diagnosi: ellisse non valida (dato 0), distanza NaN e oltre
  `kMaxCoordinate` (dato 1).

## Regole della tappa che valgono qui

- **Contratto:** `arc_length.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Costruzioni, non decisioni** (ADR 0020, Valutazione): le sole fasce sono la
  `Location` vicino agli estremi e il giro intero (#341).
- **Gli interni della 0.3** (`ellipse_meaning.hpp`) si usano senza cambiarli.
- **Determinismo** (ADR 0020, punto 6): trigonometria solo con `robust`.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `arc_length_ellipse_test.cpp`: un arco diviso in due con `pointAtDistance` ha
  la lunghezza somma delle parti; da `start` a d e da `end` a L − d lo stesso
  punto; un'ellisse di rapporto 1 come un cerchio; su dati generati in modo
  deterministico.
- I casi di RS13a e RS13b passano.

## Fatto quando

- `length`, `pointAtDistance` e `area` per `Ellipse` sono realizzate come
  dichiara `arc_length.hpp`.
- I casi di `[0.4-RS13a]` e `[0.4-RS13b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

L8 di `autocad-break-lengthen.dxf` (entità `A2`, ellisse intera), che AutoCAD
misura 72.4463:

```json
{ "versione": 1, "id": "lunghezza-ellisse-l8", "componente": "geom2d",
  "ingresso": { "operazione": "ellipseLength",
    "ellisse": { "centro": [279.6, 87.3], "asse_maggiore": [15.79999999999994, 0],
                 "rapporto": 0.3924050632911404,
                 "parametro_iniziale": 0, "parametro_finale": 0 } } }
```

L'ellisse intera con i due parametri uguali, come in PS11; nel file i
parametri sono 0 e 6,283185307179585. Negli altri casi: L3 (entità `9D`,
l'arco da 0 a 2,187519862270923).

- **Strumenti:** la forma `ellisse` della 0.3 (`readEllipse` è su `main`) e
  l'estremo `da` di PS1 (`readMeasuredFrom`), che `ellipsePointAtDistance`
  legge: PS1 è in «Dipende da» di RS13a, RS13b e PS13, e la catena parte
  subito dopo di lui. Il validatore di `main`. Le fonti (DXF, ricette e
  cronologie) le registra RS0.
- **Dipendenze:** nessuna funzione di altri pacchetti della tappa; solo la
  lettura dei casi di PS1.
- **Fonte:** `arc_length.hpp` e ADR 0020 (le prove eseguite su L3 e L8).
- **Regole già scritte:** `kRelativeLengthError`, `kRelativeAreaError`; il giro
  intero (#341); la fascia della `Location` vicino agli estremi.
- **Risposte condivise:** nessuna. Funzioni nuove; RT22 e RT23 di Tecnigrafo
  nascono dopo, con il sottomodulo a questo pacchetto o dopo.
