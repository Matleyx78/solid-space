# [0.4-PS7] `geom2d`: `nearest`, piedi delle perpendicolari e tangenti della spline

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #382
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. La revisione di Codex è mirata,
  in fascia forte, sulla fascia della scelta, sugli spigoli e sui tratti di
  soluzioni
- **Riferimenti:** issue `[0.4-RS7a]` (#380), agente codex, fascia forte;
  `[0.4-RS7b]` (#381), agente codex, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/spline.hpp`
  (`SplineNearest`, `nearest`); `geom2d/include/solid_space/geom2d/any_tangency.hpp`
  (`SplinePoint`, `SplineStretch`, `SplineSolutions`, `tangentsFrom`,
  `perpendicularFeet`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS2
  (#371), PS3 (#372); RS7a (#380), RS7b (#381)
- **Sblocca in Tecnigrafo:** PT13 (scelta con un clic, snap *Vicino*,
  *Perpendicolare* e *Tangente*); con altri, PT15 (*Add control point*), PT18
  e PT22 (il pezzo scelto di `TRIM` e `BREAK`)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0019](../../adr/0019-spline-nel-piano.md) (Decisione,
  punti 4 e 9); [ADR 0022](../../adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md)
  (Decisione, punto 8); `spline.hpp`, `SplineNearest` e `nearest`;
  `any_tangency.hpp`, fino a `perpendicularFeet`; `ellipse.hpp`, `nearest`
  (la stessa fascia); `geom2d/src/spline_meaning.hpp` (PS2) e
  `geom2d/src/bernstein.hpp` (PS3)

## File

- `geom2d/src/spline_nearest.cpp`, `geom2d/src/spline_tangency.cpp` (nuovi)
- `geom2d/src/spline_feet.hpp` (nuovo, interno: i candidati comuni alle tre
  funzioni)
- `tests/geom2d/spline_nearest_test.cpp`, `tests/geom2d/spline_tangency_test.cpp`
  (nuovi)
- `tests/corpus/esegui/op_spline_nearest.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS7a.txt` e `0.4-RS7b.txt`

Nessun `CMakeLists.txt`.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni:

```cpp
// spline.hpp
struct SplineNearest { Point2 point; double distance = 0.0; SplinePosition position; };
[[nodiscard]] Result<SplineNearest> nearest(const Spline& spline, Point2 p);
// any_tangency.hpp
struct SplinePoint { Point2 point; SplinePosition position; };
struct SplineStretch { bool whole = false; SplinePoint from; SplinePoint to; };
struct SplineSolutions { std::vector<SplinePoint> points;
                         std::vector<SplineStretch> stretches; };
[[nodiscard]] Result<SplineSolutions> tangentsFrom(Point2 point, const Spline& spline);
[[nodiscard]] Result<SplineSolutions> perpendicularFeet(Point2 point, const Spline& spline);
```

- **I candidati comuni** (`spline_feet.hpp`, interno): i piedi delle
  perpendicolari sono le radici di (C(u) − p) · C'(u), i punti di tangenza
  quelle di (C(u) − p) × C'(u), sui numeratori razionali di ogni arco, isolate
  con PS3; gli spigoli e gli estremi da PS2. Un tratto in cui il polinomio è
  quasi nullo (gruppo di PS3 lungo) è un tratto di soluzioni (#350) se lo è
  davvero (una spline diritta sulla retta per il punto, un arco di cerchio visto
  dal centro), altrimenti sta nella fascia.
- **Gli intervalli non risolti di PS3** non sono gruppi: si trattano come
  dice la scheda di [PS4](PS4-due-curve.md) («le celle non risolte, a valle»),
  senza allargare la fascia.
- **`nearest`**: le garanzie e la fascia dell'intestazione, come `nearest`
  dell'ellisse: i candidati (estremi di una aperta, piedi, spigoli), il più
  vicino fuori dalla fascia, uno qualunque di quelli che la soddisfano dentro;
  il punto, la distanza e il parametro entro `kRelativeNearestError` · N; un
  estremo è bit per bit quello di `endpoints`. Su una chiusa la cucitura ha la
  posizione `atStart` con u_p (#354).
- **`perpendicularFeet`** e **`tangentsFrom`**: tutte le soluzioni in ordine
  lungo la spline, con i tratti; agli spigoli e agli estremi le due tangenti da
  un lato e dall'altro; il punto stesso quando sta sulla curva; uno spigolo che
  non è un piede non si elenca (#363).

### Casi di verifica (per RS7a e RS7b)

| Dato | Forma in `ingresso` |
|---|---|
| spline | la forma di PS1, sotto la chiave `spline` |
| punto | un punto, sotto la chiave `punto` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `splineNearest` | `spline`, `punto` | `punto`, `distanza`, `posizione` (forma di PS1), oppure le proprietà `distanza_minima` e `sulla_curva`; oppure `diagnosi` (`dato` 0 o 1) |
| `splineTangentsFrom`, `splinePerpendicularFeet` | `punto`, `spline` | `punti` (lista di `{"punto", "posizione"}`), `tratti` (lista di `{"intera", "da", "a"}`), oppure la proprietà `contiene`; oppure `diagnosi` (`dato` 0 o 1, come l'intestazione li numera) |

Le proprietà, per i casi nella fascia: `distanza_minima` è la distanza esatta
d* dalla curva, e l'operazione controlla che la distanza restituita stia fra
d* − errore e d* + 2 · errore; `sulla_curva` vero vuol dire che `pointAt` del
parametro restituito sta entro l'errore dal punto restituito; `contiene` è un
punto con una tolleranza, e l'operazione controlla che uno dei punti
restituiti gli stia vicino (lo snap di AutoCAD prende quello vicino al cursore,
ADR 0022, «I casi della richiesta»). Errore: `kRelativeNearestError · N`.

**RS7a** (fascia forte; radici con `decimal` a molte cifre) copre almeno:

- `nearest`: punti fuori dalla curva, sulla curva, vicino a uno spigolo (lo
  spigolo come candidato), oltre gli estremi (l'estremo, bit per bit), alla
  stessa distanza da due tratti (proprietà), sulla cucitura di una chiusa
  (`atStart`, u_p);
- `tangentsFrom`: dal punto fuori, con più tangenti; da un punto sulla curva;
  a uno spigolo (le due tangenti); una spline di grado 1 con un lato sulla retta
  per il punto (un tratto);
- `perpendicularFeet`: più piedi; una spline razionale di grado 2 che è un arco
  di cerchio, dal suo centro (un tratto); uno spigolo che non è un piede (non
  elencato, #363) ma è il candidato di `nearest`;
- alle scale dell'ADR 0009.

**RS7b** (fascia leggera) copre almeno:

- dai file di AutoCAD (RS0): `_nea`, `_per` e `_tan` di SA–SE di
  `autocad-spline-snap` (aperte e chiuse, per passaggi, per vertici,
  razionale), con il punto d'arrivo della `LINE` come verità entro 5e-4 (guida
  dei DXF della 0.8.2) e il punto indicato della ricetta come ingresso;
- casi ordinari alle scale dell'ADR 0009;
- le diagnosi: spline non valida (dato 0), punto NaN e oltre `kMaxCoordinate`
  (dato 1).

## Regole della tappa che valgono qui

- **Contratto:** `spline.hpp` e `any_tangency.hpp` non cambiano, commenti
  compresi. Se qualcosa manca o non torna, fermati come dice AGENTS.md.
- **La fascia** (ADR 0019, punto 4; ADR 0013, punto 4): come per `nearest`
  dell'ellisse; nessun caso la impone.
- **Gli interni** di PS2 e PS3 si usano senza cambiarli. `fillet` di
  `any_tangency.hpp` è di PS16, in un file suo.
- **Determinismo** (ADR 0019, punto 10): calcolo nei `.cpp`, nessuna
  trigonometria.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `spline_nearest_test.cpp`: la distanza restituita non supera quella di un
  punto di `pointAt` su una griglia fitta più l'errore; `nearest` restituisce
  uno dei piedi di `perpendicularFeet`, un estremo o uno spigolo (ADR 0022,
  «Verifica»); su dati generati in modo deterministico.
- `spline_tangency_test.cpp`: ogni punto di `tangentsFrom` ha la tangente per il
  punto entro l'errore, ogni piede la perpendicolare; ordine lungo la spline.
- I casi di RS7a e RS7b passano.

## Fatto quando

- `nearest`, `tangentsFrom` e `perpendicularFeet` sono realizzate come
  dichiarano `spline.hpp` e `any_tangency.hpp`.
- I casi di `[0.4-RS7a]` e `[0.4-RS7b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

`_nea` su SC di `autocad-spline-snap.dxf` (entità `A6`, per vertici), dal
punto indicato nella ricetta (250,216; 42,254); AutoCAD arriva in
(250,1092368414026; 41,97346627084053), fine della `LINE` `156`:

```json
{ "versione": 1, "id": "spline-vicino-sc-snap", "componente": "geom2d",
  "ingresso": { "operazione": "splineNearest",
    "spline": { "grado": 3, "nodi": [0, 0, 0, 0, 1, 2, 2, 2, 2],
                "punti_di_controllo": [[222.6, 19.4], [238.1, 58.7], [261.9, 17.2],
                                       [284.3, 61.79999999999999], [307.5, 23.6]] },
    "punto": [250.216, 42.254] } }
```

Negli altri casi: `_per` e `_tan` della stessa spline (`LINE` `157` e `158`).

- **Strumenti:** la forma `spline` di PS1, in «Dipende da» di RS7a e RS7b; il
  validatore di `main`. Le fonti (il DXF e la ricetta `.scr`, da cui vengono i
  punti indicati) le registra RS0.
- **Dipendenze:** PS2 (il significato e `pointAt` per la proprietà
  `sulla_curva`), PS3 (le radici).
- **Fonte:** `spline.hpp`, `any_tangency.hpp`, ADR 0019 e 0022.
- **Regole già scritte:** la fascia di `nearest` (come l'ellisse); i tratti
  (#350), lo spigolo che non è un piede (#363), la cucitura (#354).
- **Risposte condivise:** nessuna. Funzioni nuove; RT13 di Tecnigrafo nasce
  dopo, con il sottomodulo a questo pacchetto o dopo.
