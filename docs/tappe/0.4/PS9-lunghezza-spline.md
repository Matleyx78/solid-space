# [0.4-PS9] `geom2d`: lunghezza, punto a una distanza e area della spline

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #388
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. La revisione di Codex è mirata,
  in fascia forte, sulla garanzia dell'errore della quadratura
- **Riferimenti:** issue `[0.4-RS9a]` (#386), agente codex, fascia forte;
  `[0.4-RS9b]` (#387), agente codex, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/arc_length.hpp`
  (`kRelativeLengthError`, `kRelativeAreaError`, `MeasuredFrom`,
  `SplineStation`; `length`, `pointAtDistance` e `area` per `Spline`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS2
  (#371); RS9a (#386), RS9b (#387)
- **Sblocca in Tecnigrafo:** PT13 (snap *Medio*); con PS13, PT22 e PT23
  (`LENGTHEN` *Total* su una spline, lunghezza e area nel pannello)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0020](../../adr/0020-lunghezza-ellisse-e-spline.md)
  (Valutazione; Decisione, punti 2, 4–7); `arc_length.hpp`, le dichiarazioni
  per `Spline` e le costanti; `geom2d/src/spline_meaning.hpp` (PS2: derivate e
  inviluppi con errore garantito); la scheda sorella
  [PS13](PS13-lunghezza-ellisse.md) (le stesse funzioni per l'ellisse, in un
  file suo)

## File

- `geom2d/src/arc_length_spline.cpp` (nuovo)
- `tests/geom2d/arc_length_spline_test.cpp` (nuovo)
- `tests/corpus/esegui/op_arc_length_spline.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS9a.txt` e `0.4-RS9b.txt`

Nessun `CMakeLists.txt`. Le funzioni per `Ellipse` sono di PS13, in
`arc_length_ellipse.cpp`.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `arc_length.hpp`:

```cpp
enum class MeasuredFrom : std::uint8_t { start, end };
struct SplineStation { Point2 point; SplinePosition position; };
[[nodiscard]] Result<double> length(const Spline& spline);
[[nodiscard]] Result<SplineStation> pointAtDistance(const Spline& spline, MeasuredFrom from,
                                                    double distance);
[[nodiscard]] Result<double> area(const Spline& spline);
```

- **`length`**: la lunghezza della curva com'è (mai il prolungamento), una
  volta intorno per una chiusa, entro `kRelativeLengthError` · max(M, L):
  quadratura di Gauss-Legendre adattiva arco per arco, spezzata agli spigoli,
  con il resto garantito dalle derivate sugli intervalli (PS2). Nodi e pesi
  della quadratura sono costanti `double` scritte nel codice (ADR 0020, punto
  6), non calcolati con la libreria standard.
- **`pointAtDistance`**: dentro la curva, da 0 alla lunghezza che `length`
  restituisce, comprese; il punto e la `SplinePosition`, con il parametro
  ricavato dalla lunghezza (Newton protetto sugli intervalli); agli estremi
  esatti (0 e il `double` di `length`) il punto di `endpoints` bit per bit e la
  posizione `atStart` o `atEnd` (su una chiusa, `atStart` con u_p). Fra la
  lunghezza esatta e il `double` vale la fascia di #340.
- **`area`**: il valore assoluto dell'area con segno, l'integrale di
  (x dy − y dx) / 2 lungo la curva e la corda dalla fine all'inizio, entro
  `kRelativeAreaError` · M²: con una formula chiusa sui punti di controllo
  degli archi non razionali (l'integranda è un polinomio), con la quadratura
  su quelli razionali.

### Casi di verifica (per RS9a e RS9b)

| Dato | Forma in `ingresso` |
|---|---|
| spline | la forma di PS1, sotto la chiave `spline` |
| estremo | `da`: `"start"` o `"end"` (forma di PS1) |
| distanza | un numero, sotto la chiave `distanza` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `splineLength` | `spline` | `lunghezza`, oppure `diagnosi` (`dato` 0) |
| `splinePointAtDistance` | `spline`, `da`, `distanza` | `punto`, `posizione` (forma di PS1), oppure `diagnosi` (`dato` 0 o 1) |
| `splineArea` | `spline` | `area`, oppure `diagnosi` (`dato` 0) |

Tolleranze: lunghezza `kRelativeLengthError · max(M, L)`; area
`kRelativeAreaError · M²`; il punto `kRelativePointError` più lo spostamento
lungo la curva che l'errore della lunghezza permette; i punti agli estremi
esatti. Per i valori di AutoCAD, la tolleranza delle quattro cifre (5e-5).

**RS9a** (fascia forte; integrali indipendenti ad alta precisione, Gauss-Legendre
in `decimal` o `mpmath`, con la stima dell'errore scritta in `provenienza`)
copre almeno:

- lunghezze note: grado 1 (la spezzata, somma di radici), una cubica di Bézier
  diritta con i punti di controllo non equidistanti (la corda), una razionale
  di grado 2 che è un arco di cerchio (r · θ) e il cerchio intero chiuso;
- spline con spigoli, con pesi da 2^-10 a 2^10, chiuse agganciate e no, con
  estremi stazionari; alle scale dell'ADR 0009;
- aree: un poligono con una spline chiusa di grado 1, il cerchio razionale
  (π r²), una aperta chiusa dalla corda;
- `pointAtDistance` ai limiti: la distanza 0 (l'estremo bit per bit), una
  distanza negativa (`outOfDomain`) e una oltre la lunghezza esatta più della
  fascia di #340 (per esempio L · (1 + 2^-30), `outOfDomain`); il punto a metà
  di una chiusa; dall'estremo `end`. Nessun caso fra la lunghezza esatta e il
  `double` di `length`, né su quel `double`: non è un valore atteso
  indipendente, e un ulp sopra può ancora stare nella fascia (#340). Quel
  limite lo prova un test di unità (sotto).

**RS9b** (fascia leggera) copre almeno:

- dai file di AutoCAD (RS0): le righe `Current length` di L4 (55.4623) e L9
  (la spline chiusa: la lunghezza vera, 82.57846, con la nota dell'ADR 0020,
  punto 8) di `autocad-break-lengthen`; `_mid` di SA–SE di
  `autocad-spline-snap` (la `LINE` come verità entro 5e-4); `LENGTHEN`
  *Total* 47,3 sulla spline aperta di `autocad-curve-modifica` (y 720: il
  nuovo estremo è il punto a 47,3 dall'estremo che resta);
- casi ordinari: spline di grado 3 alle scale dell'ADR 0009;
- le diagnosi: spline non valida (dato 0), distanza NaN e infinita (dato 1).

## Regole della tappa che valgono qui

- **Contratto:** `arc_length.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Costruzioni, non decisioni** (ADR 0020, Valutazione): l'unica fascia è
  quella degli estremi della distanza (#340).
- **Gli interni** di PS2 si usano senza cambiarli.
- **Determinismo** (ADR 0020, punto 6): nodi e pesi di Gauss-Legendre come
  costanti `double` scritte nel codice; nessuna trigonometria.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `arc_length_spline_test.cpp`:
  - la composizione con `length` (#340): `pointAtDistance` alla distanza
    uguale al `double` di `length`, da `start` e da `end`, dà l'altro estremo
    bit per bit con `atEnd` (o `atStart` su una chiusa); il `double` successivo
    più in là della fascia dà `outOfDomain`;
  - l'additività senza `part` (PS10): una spline con un nodo interno ripetuto
    grado volte si divide lì in due spline scritte nel test (i punti di
    controllo e i nodi di ciascuna parte sono un sottoinsieme di quelli della
    spline, senza calcoli), e la lunghezza intera è la somma delle due entro
    l'errore;
  - `pointAtDistance` da `start` a d e da `end` a L − d danno lo stesso punto
    entro l'errore; i parametri crescono con la distanza; la lunghezza non
    cambia invertendo la spline; su dati generati in modo deterministico.
- I casi di RS9a e RS9b passano.

## Fatto quando

- `length`, `pointAtDistance` e `area` per `Spline` sono realizzate come
  dichiara `arc_length.hpp`.
- I casi di `[0.4-RS9a]` e `[0.4-RS9b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

L4 di `autocad-break-lengthen.dxf` (entità `9E`), che AutoCAD misura 55.4623
(cronologia, riga `Current length`; una spezzata di 400 000 lati in questa
preparazione dà 55,462269):

```json
{ "versione": 1, "id": "lunghezza-spline-l4", "componente": "geom2d",
  "ingresso": { "operazione": "splineLength",
    "spline": { "grado": 3,
      "nodi": [0, 0, 0, 0, 18.38613608129777, 35.58206583225921,
               53.19598078606775, 53.19598078606775, 53.19598078606775,
               53.19598078606775],
      "punti_di_controllo": [[121.4, 80.6], [125.0922012897677, 88.20814332050263],
        [132.2375932730297, 102.9319251577727], [146.9705815474059, 76.09413461284541],
        [155.1574255362783, 89.24540615194444], [159.3, 95.9]] } } }
```

Negli altri casi: `splinePointAtDistance` a metà della stessa (lo snap *Medio*);
L9 (entità `A3`).

- **Strumenti:** la forma `spline` di PS1, in «Dipende da» di RS9a e RS9b; il
  validatore di `main`. Le fonti (DXF e cronologia) le registra RS0.
- **Dipendenze:** PS2 (derivate e inviluppi con errore garantito, `endpoints`).
- **Fonte:** `arc_length.hpp` e ADR 0020 (le prove eseguite su L3, L4, L8, L9).
- **Regole già scritte:** `kRelativeLengthError`, `kRelativeAreaError`; il
  limite della distanza (#340).
- **Risposte condivise:** nessuna. Funzioni nuove; RT13, RT22 e RT23 di
  Tecnigrafo nascono dopo, con il sottomodulo a questo pacchetto o dopo. L9 di
  Tecnigrafo confronta con la lunghezza vera (note per le schede del piano
  della 0.8.2).
