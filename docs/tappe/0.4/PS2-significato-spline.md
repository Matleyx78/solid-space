# [0.4-PS2] `geom2d`: significato della spline, estremi e punto

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #371
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** issue `[0.4-RS2a]` (#369), agente codex, fascia forte;
  `[0.4-RS2b]` (#370), agente codex, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/spline.hpp` (`Spline`,
  `SplinePosition`, `magnitude`, `isClosed`, `endpoints`, `pointAt`; il
  significato esatto, il prolungamento e il controllo dei dati che valgono per
  tutte le altre funzioni)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS1
  (#368); RS2a (#369), RS2b (#370)
- **Sblocca in Tecnigrafo:** lo snap *Fine* di PT13 (`endpoints`); i test di
  PT12, se chiamano le funzioni; e, dentro solid-space, dodici pacchetti
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0019](../../adr/0019-spline-nel-piano.md) (Decisione,
  punti 2–6 e 10; «Che cosa lo rende possibile»); `spline.hpp` per intero;
  `curves.hpp` («Checking the data», gli errori dei punti, la regola sotto
  2^-50); `geom2d/src/exact/interval.hpp` e `dyadic.hpp`; come esempio di
  significato interno, `geom2d/src/ellipse_meaning.hpp` della 0.3

## File

- `geom2d/src/spline_meaning.hpp`, `geom2d/src/spline_meaning.cpp` (nuovi,
  interni)
- `geom2d/src/spline.cpp` (nuovo: le quattro funzioni pubbliche)
- `tests/geom2d/spline_meaning_test.cpp`, `tests/geom2d/spline_test.cpp`
  (nuovi)
- `tests/corpus/esegui/op_spline.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS2a.txt` e `0.4-RS2b.txt`

Nessun `CMakeLists.txt`. `tests/geom2d/spline_contract_test.cpp` non si tocca.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `spline.hpp`:

```cpp
struct Spline { int degree = 3; std::vector<double> knots;
                std::vector<Point2> controlPoints; std::vector<double> weights; };
struct SplinePosition { Location location = Location::inside; double parameter = 0.0; };
[[nodiscard]] Result<double> magnitude(const Spline& spline);
[[nodiscard]] Result<bool> isClosed(const Spline& spline);
[[nodiscard]] Result<Endpoints> endpoints(const Spline& spline);
[[nodiscard]] Result<Point2> pointAt(const Spline& spline, double parameter);
```

e l'intestazione interna `spline_meaning.hpp`, che dodici pacchetti usano senza
cambiarla. Deve dare, documentato nel commento:

- **il controllo dei dati** nell'ordine di `spline.hpp` (una funzione che dà la
  prima diagnosi con il numero del dato), compresi i nodi d'estremo ripetuti
  più di grado + 1 volte (#335), con i punti di controllo non usati
  controllati ma fuori dalla curva, lo spigolo di *Kink* valido e il nodo
  interno ripetuto grado + 1 volte fra due punti diversi rifiutato;
- **la forma preparata** di una spline valida: l'intervallo utile, i punti di
  controllo usati, se è agganciata a ciascun estremo, la grandezza M, e gli
  archi di Bézier razionali di ogni intervallo di nodi di lunghezza positiva
  (algoritmo di Boehm), in coordinate omogenee, con i coefficienti come
  `exact::Interval` che contengono quelli esatti;
- **le valutazioni con errore garantito**: il punto e le derivate fino
  all'ordine k a un parametro, e l'inviluppo (un rettangolo di intervalli) dei
  punti e della prima derivata su un intervallo di parametri, che PS3–PS16
  usano per scartare, suddividere e certificare;
- **gli spigoli**: i parametri dei nodi interni ripetuti grado o grado + 1
  volte dove le due direzioni da un lato e dall'altro differiscono, con le due
  direzioni;
- **gli estremi e il prolungamento**: gli estremi esatti, la chiusura decisa in
  modo esatto, le direzioni d'uscita e d'arrivo come limiti delle corde, con
  gli estremi stazionari (#336: il primo parametro dove la curva lascia il
  punto, la prima derivata non nulla), la velocità sulle semirette e il punto
  di una semiretta a un parametro;
- **il punto arrotondato** a un parametro entro `kRelativePointError` ·
  max(M, |p|), uguale bit per bit al punto di controllo agli estremi
  agganciati, che `pointAt`, `part` e gli altri usano, così che gli estremi
  coincidano dappertutto.

Le quattro funzioni pubbliche sono queste parti e nient'altro, come dice
l'intestazione: `magnitude` (anche per una spline degenere), `isClosed`
esatta, `endpoints` (bit per bit dai punti di controllo agganciati, gli stessi
bit per inizio e fine di una chiusa), `pointAt` anche sulle semirette (fuori
dall'intervallo utile di una chiusa: `outOfDomain` sul dato 1). Quando i nodi
sono così grandi che due `double` consecutivi del parametro danno punti più
lontani dell'errore (#337), vale l'errore che dice `SplinePosition`.

Se il pacchetto supera la misura, si divide togliendo il prolungamento
(semirette, estremi stazionari, `pointAt` fuori dall'intervallo utile) in un
pacchetto a sé, subito dopo, con una riga in «Modifiche al piano».

### Casi di verifica (per RS2a e RS2b)

| Dato | Forma in `ingresso` |
|---|---|
| spline | la forma di PS1 (`readSpline`), sotto la chiave `spline` |
| parametro | un numero, sotto la chiave `parametro` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `splineMagnitude` | `spline` | `grandezza` (esatta), oppure `diagnosi` (`dato` 0) |
| `splineIsClosed` | `spline` | `chiusa` (booleano), oppure `diagnosi` |
| `splineEndpoints` | `spline` | `inizio`, `fine` (punti; esatti quando la scheda dice «bit per bit»), oppure `diagnosi` |
| `splinePointAt` | `spline`, `parametro` | `punto`, oppure `diagnosi` (`dato` 0 o 1) |

I punti con tolleranza `kRelativePointError · max(M, |p|)`; le decisioni e i
punti bit per bit esatti. I punti esatti di una NURBS a un parametro razionale
sono razionali: si calcolano con `fractions` di Python sulle frazioni dei
`double` (de Boor o la definizione di Cox e de Boor), mai con il programma.

**RS2a** (fascia forte) copre almeno:

- il significato: gradi 1, 2, 3, 5 e 10; nodi non agganciati (gli estremi non
  sono punti di controllo); nodi d'estremo ripetuti più di grado + 1 volte, con
  i punti di controllo non usati diversi dagli altri (#335); nodi interni
  ripetuti grado volte (spigolo) e grado + 1 volte fra due punti uguali (F9 di
  `autocad-splinedit`, valida); razionali con pesi da 2^-10 a 2^10;
- la chiusura: chiusa agganciata, chiusa non agganciata (periodica scritta da
  un altro programma), quasi chiusa con l'ultimo punto a un ulp (non chiusa);
- gli estremi stazionari (#336): i primi punti di controllo uguali, la
  semiretta con la direzione dove la curva lascia il punto e la velocità della
  prima derivata non nulla; `pointAt` sulle due semirette a distanze note;
- i parametri ai limiti dell'intervallo utile (u_p, u_n, un ulp dentro e
  fuori); alle scale dell'ADR 0009 (millimetri vicino all'origine,
  coordinate di 1e5, figura traslata di 1e6). Il caso #337 (parametri che i
  `double` non sanno tenere) non impone un valore: o non si scrive, o si
  scrive solo la diagnosi assente.

**RS2b** (fascia leggera) copre almeno:

- dai file di AutoCAD (RS0): V2, V3, V5, V10, VC e VE di
  `autocad-spline-vertici`; R1–R4 di `autocad-spline-razionali`; G1 e G2 di
  `autocad-spline-a-mano`; C1–C6 di `autocad-spline-cv-a-mano`; gli estremi
  (`_end`) di SA–SE di `autocad-spline-snap`, con i punti delle `LINE` come
  verità entro la loro precisione (5e-4, guida dei DXF della 0.8.2): grandezza,
  chiusura (VC e VE chiuse, ADR 0019, «I casi della richiesta») ed estremi;
- le diagnosi, nell'ordine di `spline.hpp`, una per riga: grado 0 e 11, troppi
  pochi punti di controllo, numero di nodi e di pesi sbagliati, NaN e infinito,
  nodi decrescenti, intervallo utile vuoto, nodo interno ripetuto più di
  grado + 1 volte, peso zero e negativo, coordinata e nodo oltre
  `kMaxCoordinate`, rapporto dei pesi 2^20 (valido) e appena oltre
  (`outOfDomain`), tutti i punti usati uguali (`degenerateCurve`, anche con un
  punto non usato diverso); per `pointAt`, parametro NaN, fuori
  dall'intervallo di una chiusa, su una semiretta oltre `kMaxCoordinate`.

## Regole della tappa che valgono qui

- **Contratto:** `spline.hpp` non cambia, commenti compresi. Se qualcosa manca
  o non torna, fermati come dice AGENTS.md.
- **La fascia** (ADR 0019, punto 4; `spline.hpp` in testa) non tocca queste
  funzioni: il controllo dei dati e `isClosed` sono esatti, il resto sono
  costruzioni con il loro errore.
- **Gli interni delle tappe 0.2 e 0.3** si usano senza cambiarli
  (`exact/interval.hpp`, `exact/dyadic.hpp`); ciò che manca va nei tuoi file.
- **Determinismo** (ADR 0008, punto 5; ADR 0019, punto 10): calcolo nei
  `.cpp`, solo somme, prodotti, quozienti, radici quadrate e confronti; nessuna
  trigonometria.
- **Interfaccia interna:** `spline_meaning.hpp` la usano dodici pacchetti
  (piano, «File comuni»). Scrivila completa e documentata; chi viene dopo non
  la cambia.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `spline_meaning_test.cpp`: gli archi di Bézier contengono la curva esatta
  (confronto con un calcolo esatto su parametri diadici); le derivate a errore
  garantito; gli spigoli; le direzioni agli estremi stazionari; il controllo dei
  dati nell'ordine, un caso per diagnosi.
- `spline_test.cpp`: `endpoints` uguale a `pointAt(u_p)` e `pointAt(u_n)` bit per
  bit; spline traslata di una potenza di due dà gli stessi punti traslati;
  inversione dei nodi e dei punti di controllo dà la stessa curva al contrario,
  su dati generati in modo deterministico.
- I casi di RS2a e RS2b passano.

## Fatto quando

- `magnitude`, `isClosed`, `endpoints` e `pointAt` sono realizzate come dichiara
  `spline.hpp`; `spline_meaning.hpp` documenta controllo, forma preparata,
  valutazioni, spigoli e prolungamento per i pacchetti che seguono.
- I casi di `[0.4-RS2a]` e `[0.4-RS2b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

La spline V3 di `autocad-spline-vertici.dxf` (entità `C5`, `PLINE` → `PEDIT`
*Spline* → `SPLINE` *Object*), letta dal file:

```json
{ "versione": 1, "id": "spline-punto-v3-meta", "componente": "geom2d",
  "ingresso": { "operazione": "splinePointAt",
    "spline": { "grado": 3, "nodi": [0, 0, 0, 0, 1, 2, 2, 2, 2],
                "punti_di_controllo": [[11.9, 53.6], [24.3, 72.4], [39.1, 57.2],
                                       [53.6, 75.8], [68.2, 52.9]] },
    "parametro": 1.5 } }
```

Negli altri casi: `splineEndpoints` sulla stessa spline (agganciata: gli
estremi sono `[11.9, 53.6]` e `[68.2, 52.9]` bit per bit), `splineIsClosed`
su VC (entità `142`, `70` 11).

- **Strumenti:** la forma `spline` e `readSpline` di PS1, in «Dipende da» di
  RS2a e RS2b; il validatore di `main`. La fonte la registra RS0.
- **Dipendenze:** nessuna funzione di altri pacchetti.
- **Fonte:** `spline.hpp` e ADR 0019; i dati da `autocad-spline-vertici.dxf`.
- **Regole già scritte:** `kRelativePointError` di `curves.hpp`; estremi
  stazionari e semirette in `Spline` (#336); parametri che i `double` non
  sanno tenere in `SplinePosition` (#337).
- **Risposte condivise:** nessuna. Le funzioni sono nuove e nessun caso
  esistente cambia; i riferimenti di Tecnigrafo che citeranno questi casi
  (RT13) nascono dopo, con il sottomodulo a questo pacchetto o dopo.
