# [0.4-PS5] `geom2d`: `fitSpline` e `kinkSpline`

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #376
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** issue `[0.4-RS5a]` (#374), agente codex, fascia forte;
  `[0.4-RS5b]` (#375), agente codex, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/spline_fit.hpp`
  (`kRelativeFitError`, `KnotParameterization`, `FitData`, `fitSpline`,
  `kinkSpline`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS2
  (#371); RS5a (#374), RS5b (#375)
- **Sblocca in Tecnigrafo:** PT14 (`SPLINE` per punti di passaggio); con altri,
  PT15 (*Fit data*, *Kink*) e PT17 (i grip sui punti di passaggio)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0023](../../adr/0023-spline-per-punti-di-passaggio.md)
  (Valutazione, «prove eseguite»; Decisione, punti 2–5 e 8); `spline_fit.hpp`,
  fino a `kinkSpline`; `spline.hpp` (il controllo dei dati: il risultato non è
  mai una spline che `spline.hpp` rifiuta); `geom2d/src/spline_meaning.hpp` di
  PS2

## File

- `geom2d/src/spline_fit.cpp` (nuovo)
- `tests/geom2d/spline_fit_test.cpp` (nuovo)
- `tests/corpus/esegui/op_spline_fit.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS5a.txt` e `0.4-RS5b.txt`

Nessun `CMakeLists.txt`. `tests/geom2d/spline_fit_contract_test.cpp` non si
tocca.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `spline_fit.hpp`:

```cpp
inline constexpr double kRelativeFitError = 0x1p-44;
enum class KnotParameterization : std::uint8_t { chord, squareRoot, uniform };
struct FitData { std::vector<Point2> points; KnotParameterization knots;
                 std::optional<Point2> startTangent; std::optional<Point2> endTangent;
                 bool closed = false; double tolerance = 0.0; };
[[nodiscard]] Result<Spline> fitSpline(const FitData& fit);
[[nodiscard]] Result<Spline> kinkSpline(const FitData& fit, std::size_t index);
```

- **Con tolleranza 0, l'interpolazione di AutoCAD** (ADR 0023, punto 2): grado
  3, nodi uguali ai parametri dei punti (distanze, loro radici, passi uguali),
  agganciati, m + 3 punti di controllo; agli estremi aperti la derivata data
  (punto 3: il versore per il rapporto fra la somma delle distanze e l'ultimo
  parametro) o la derivata seconda nulla; chiusa senza tangente la spline
  periodica, chiusa con la tangente quella agganciata con la derivata ai due
  estremi. Primo e ultimo punto di controllo bit per bit; gli altri entro
  `kRelativeFitError` · M della soluzione esatta: il sistema (tridiagonale, o
  ciclico per le chiuse) si risolve in un ordine fisso, con un errore garantito
  che il commento accanto al codice dimostra (dominanza diagonale).
- **Con tolleranza diversa da 0, il metodo nostro** (punto 4, D3): stessi nodi,
  stesso numero di punti di controllo, stesse condizioni agli estremi, estremi
  nei punti dati bit per bit, ogni altro punto entro tolleranza + l'errore. È la
  scelta delicata del pacchetto: scrivi nel commento il metodo (per esempio
  l'interpolazione con i punti interni spostati verso la curva più liscia,
  finché ogni punto resta entro la tolleranza) e perché è deterministico; nessun
  caso impone i suoi punti di controllo.
- **`kinkSpline`** (punto 5): le due parti interpolate con le derivate di
  `fitSpline` a tolleranza 0 negli stessi parametri, unite con il nodo ripetuto
  quattro volte fra due punti di controllo uguali; alla cucitura di una chiusa
  (#358) il risultato è `fitSpline` a tolleranza 0, una parte sola.
- **Le costruzioni fuori dal dominio** (#356, #357): nodi o punti di controllo
  esatti oltre `kMaxCoordinate`, parametri consecutivi più vicini dell'errore:
  come dice l'intestazione, senza arresti e senza restituire una spline che
  `spline.hpp` rifiuta (lo controlli con il controllo dei dati di PS2).

### Casi di verifica (per RS5a e RS5b)

| Dato | Forma in `ingresso` |
|---|---|
| dati di passaggio | la forma di PS1 (`readFitData`), sotto la chiave `passaggio` |
| indice di *Kink* | un intero, sotto la chiave `indice` |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `fitSpline` | `passaggio` | `spline` (forma di PS1), oppure, con una tolleranza, `nodi`, `numero_punti_di_controllo` (intero esatto), `inizio`, `fine` ed `entro_tolleranza` (vero); oppure `diagnosi` (`dato` 0) |
| `kinkSpline` | `passaggio`, `indice` | `spline`, oppure `diagnosi` (`dato` 0 o 1) |

`entro_tolleranza` lo calcola l'operazione dei casi da sé: per ogni punto di
passaggio interno, la distanza dalla curva restituita con una valutazione di
prova in `double` (de Boor su una griglia fitta e qualche passo di Newton), con
un margine di 1e-9 relativo alla tolleranza, molto più largo degli
arrotondamenti e molto più stretto di qualunque tolleranza dei file (0,65 e
oltre). Così il pacchetto non aspetta `nearest` (PS7).

Tolleranze: punti di controllo `kRelativeFitError · M`; nodi
`kRelativeFitError` per il nodo più grande; primo e ultimo punto di controllo,
grado e numero dei nodi esatti.

**RS5a** (fascia forte; valori con `decimal` a molte cifre, perché le distanze
sono radici) copre almeno:

- due punti (un segmento), tre punti allineati, punti molto vicini (1e-3) e
  molto lontani (1e5) fra loro nella stessa spline, alle scale dell'ADR 0009;
- chiusa senza tangente con tre e con quattro punti (la periodica), chiusa con
  la tangente; l'ultimo punto uguale al primo (lo stesso che ometterlo);
- le tangenti con *Square root* e *Uniform* (la scala del punto 3, nostra);
- `kinkSpline` a un punto interno, al primo e all'ultimo di una chiusa (#358),
  a un indice non valido (`dato` 1);
- le diagnosi nell'ordine dell'intestazione: NaN, tolleranza negativa, un punto
  solo, due punti per una chiusa, due punti consecutivi uguali, tangente nulla,
  coordinata oltre `kMaxCoordinate`; una tangente con componenti oltre il
  dominio è valida (#364).

**RS5b** (fascia leggera) copre almeno, dai file di AutoCAD (RS0), con i nodi
e i punti di controllo del file come verità:

- S1–S4, S6 e S7 di `autocad-spline-passaggi`; K1–K3 di
  `autocad-spline-a-mano`; F2–F4 di `autocad-spline-cv-a-mano`; la spline di
  partenza e F1, F2, F7, F8, F10 e F12 di `autocad-splinedit` (i dati di
  passaggio dopo l'opzione); F9 (*Kink*) con `kinkSpline`;
- con la tolleranza: S5 e S8 di `autocad-spline-passaggi`, F1 di
  `autocad-spline-cv-a-mano`, F13 di `autocad-splinedit`, con `nodi`,
  `numero_punti_di_controllo`, estremi ed `entro_tolleranza` (non i punti di
  controllo di AutoCAD, D3).

## Regole della tappa che valgono qui

- **Contratto:** `spline_fit.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Gli interni** di PS2 e delle tappe 0.2 e 0.3 si usano senza cambiarli.
- **Determinismo** (ADR 0023, punto 8): sistemi risolti in un ordine fisso;
  radici quadrate con `std::sqrt` (corretta per IEEE 754) o gli strumenti di
  `robust`; nessuna trigonometria.
- File comuni: nessuno. `joinToSpline` e `toPolyline` sono di PS12, in file
  suoi. Cancelli solo i file dei tuoi riferimenti in `in-attesa/`.

## Test richiesti

- `spline_fit_test.cpp`: la curva passa per i punti ai loro parametri entro
  l'errore; le condizioni agli estremi (derivata seconda nulla, tangente data,
  periodicità) verificate con le derivate di PS2; con la tolleranza, ogni punto
  entro la tolleranza e lo stesso risultato due volte; `kinkSpline` dà la stessa
  curva di `fitSpline` prima di spostare un punto di controllo; su dati generati
  in modo deterministico.
- I casi di RS5a e RS5b passano.

## Fatto quando

- `fitSpline` e `kinkSpline` sono realizzate come dichiara `spline_fit.hpp`,
  con il metodo della tolleranza scritto nel commento.
- I casi di `[0.4-RS5a]` e `[0.4-RS5b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

S1 di `autocad-spline-passaggi.dxf` (entità `8C`, `70` 1064, nodi *Chord*),
con i punti di passaggio del file:

```json
{ "versione": 1, "id": "fit-s1-tangenti-predefinite", "componente": "geom2d",
  "ingresso": { "operazione": "fitSpline",
    "passaggio": { "punti": [[11.3, 12.7], [24.9, 31.6], [41.2, 18.4],
                             [57.8, 36.1], [73.5, 14.9]],
                   "nodi": "chord" } } }
```

`atteso` sono i 7 punti di controllo e gli 11 nodi dello stesso file. Negli
altri casi: S5 con `"tolleranza": 0.85` (proprietà), F9 di `autocad-splinedit`
con `kinkSpline`.

- **Strumenti:** le forme `passaggio` e `spline` di PS1, in «Dipende da» di
  RS5a e RS5b; il validatore di `main`. Le fonti le registra RS0.
- **Dipendenze:** il controllo dei dati e le derivate di PS2; nient'altro.
- **Fonte:** `spline_fit.hpp` e ADR 0023 (le prove eseguite sui file: entro
  1e-13).
- **Regole già scritte:** `kRelativeFitError`; ADR 0023, punti 2–5; #356,
  #357 e #358 nell'intestazione.
- **Risposte condivise:** nessuna. Funzioni nuove; i riferimenti di Tecnigrafo
  RT14, RT15 e RT17 nascono dopo, con il sottomodulo a questo pacchetto.
