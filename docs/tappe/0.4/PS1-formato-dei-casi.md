# [0.4-PS1] Formato dei casi: ellisse, spline e curva qualsiasi

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #368
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno medio. Revisione di Claude in fascia
  leggera
- **Riferimenti:** non servono: infrastruttura dei casi (onda 0), provata dai
  suoi test; non cambia nessun comportamento
- **Contratto:** usa i tipi (non le funzioni) di
  `geom2d/include/solid_space/geom2d/spline.hpp`, `any_curve.hpp`,
  `arc_length.hpp`, `spline_fit.hpp`, `free_offset.hpp`, `any_tangency.hpp`
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa)
- **Sblocca in Tecnigrafo:** nulla direttamente; tutti i riferimenti della
  tappa tranne RS0 ne dipendono, e PS13 per la lettura dell'estremo (`readMeasuredFrom`)
- **Componente:** l'archivio dei casi (`tests/corpus/`)
- **Da leggere:** [tests/corpus/README.md](../../../tests/corpus/README.md)
  («Dati del piano», «Esecuzione»); `tests/corpus/esegui/plane_data.hpp`,
  `ellipse_data.hpp`, `value.hpp` e `operations.hpp`; le intestazioni del
  contratto qui sopra, solo i tipi

## File

- `tests/corpus/esegui/spline_data.hpp` (nuovo, senza `.cpp`)
- `tests/corpus/esegui/any_curve_data.hpp` (nuovo, senza `.cpp`)
- `tests/corpus/esegui/value_test.cpp` (i test delle letture e delle scritture)
- `tests/corpus/README.md`, sezione «Dati del piano»

Nessun `CMakeLists.txt`; `plane_data.*` ed `ellipse_data.hpp` non si toccano.
Nessun caso e nessuna operazione dei casi: le operazioni le scrive ogni
pacchetto di lavoro, con queste letture.

## Cosa fare

Le letture e le scritture dei dati della tappa, funzioni `inline` nel
namespace `solid_space::corpus`, come `ellipse_data.hpp` della 0.3; ogni dato
sbagliato fa fallire il caso con un messaggio che dice la chiave, come
`plane_data.cpp`. Le forme si scrivono anche nella tabella di
[tests/corpus/README.md](../../../tests/corpus/README.md), «Dati del piano»,
insieme all'ellisse, che finora stava solo nella scheda di PS4 della 0.3.

In `ingresso`:

| Dato | Forma | Lettura |
|---|---|---|
| ellisse | `{"centro": punto, "asse_maggiore": punto, "rapporto": n, "parametro_iniziale": n, "parametro_finale": n}` (quella di `ellipse_data.hpp`, ora scritta nel README) | `readEllipse` (c'è già) |
| spline | `{"grado": n, "nodi": [n, …], "punti_di_controllo": [punto, …], "pesi": [n, …]}`; `pesi` si può omettere (spline non razionale, pesi vuoti); i numeri come gli altri, anche in esadecimale | `readSpline` |
| curva qualsiasi | un oggetto con una sola chiave: una delle quattro forme di curva (`segmento`, `arco`, `cerchio`, `pezzo`), oppure `{"ellisse": ellisse}`, oppure `{"spline": spline}` | `readAnyCurve` → `geom2d::AnyCurve` |
| curva da unire | una curva qualsiasi senza `cerchio` (`JoinedCurve`), con accanto `"invertito": booleano` (falso se manca) | `readChainPiece` |
| posizione sulla spline | `{"posizione": nome di Location, "parametro": n}` | `readSplinePosition` |
| dati di passaggio | `{"punti": [punto, …], "nodi": "chord" \| "squareRoot" \| "uniform", "tangente_iniziale": punto, "tangente_finale": punto, "chiusa": booleano, "tolleranza": n}`; le due tangenti si possono omettere (nessuna tangente), `chiusa` falso e `tolleranza` 0 se mancano | `readFitData` |
| da quale estremo | `"start"` oppure `"end"` | `readMeasuredFrom` |

In `atteso` (scritture, che il confronto generico dei casi confronta chiave per
chiave):

| Dato | Forma | Scrittura |
|---|---|---|
| spline | `{"grado": intero esatto, "nodi": [approssimato, …], "punti_di_controllo": [punto, …], "pesi": [approssimato, …]}`; `pesi` è la lista vuota per una spline non razionale | `writeSpline` |
| posizione sulla spline o su una curva qualsiasi | `{"posizione": nome di Location, "parametro": approssimato}` | `writeSplinePosition`, `writeAnyPosition` |
| polilinea | `{"vertici": [[x, y, bulge], …], "chiusa": booleano}`, la stessa forma dell'ingresso | `writePolyline` |
| nomi | `KnotParameterization`, `MeasuredFrom`, `OffsetOutcome` con il nome dell'enumeratore | `writeName` (sovraccarichi nuovi, nelle intestazioni nuove) |

Esempio di ingresso (la spline V3 di `autocad-spline-vertici.dxf`, entità
`C5`, come la scriverà RS2b):

```json
{ "operazione": "splinePointAt",
  "spline": { "grado": 3, "nodi": [0, 0, 0, 0, 1, 2, 2, 2, 2],
              "punti_di_controllo": [[11.9, 53.6], [24.3, 72.4], [39.1, 57.2],
                                     [53.6, 75.8], [68.2, 52.9]] },
  "parametro": 1.5 }
```

Le operazioni dei pacchetti della tappa usano le chiavi `spline` e
`seconda_spline` per una spline, `ellisse` per un'ellisse, `prima` e
`seconda` per due curve qualsiasi, `curva` per l'ospite e `taglienti` per i
bordi di `intersectAlong`, come le operazioni di oggi.

## Regole della tappa che valgono qui

- Nessuna funzione di `geom2d` si chiama: solo i tipi. Così il pacchetto non
  aspetta nessuna realizzazione e compila con le sole intestazioni.
- Le chiavi sono in italiano, come quelle di oggi; i nomi degli enumeratori
  come nel C++.
- File comuni: nessuno. `plane_data.*` ed `ellipse_data.hpp` non si toccano:
  se serve una lettura che c'è, si chiama.

## Test richiesti

- In `value_test.cpp`: ogni lettura con un esempio valido e con un dato
  sbagliato (chiave mancante, tipo sbagliato, `grado` non intero, `curva
  qualsiasi` con due chiavi o con una chiave sconosciuta, `cerchio` in una
  curva da unire); ogni scrittura riletta dà gli stessi valori; un numero in
  esadecimale nei nodi e nei pesi resta lo stesso `double`.
- `python3 tests/corpus/valida_corpus.py` resta verde (nessun caso nuovo).

## Fatto quando

- Le letture e le scritture della tabella esistono in `spline_data.hpp` e
  `any_curve_data.hpp`, con i test in `value_test.cpp`.
- Il README del corpus documenta ellisse, spline, curva qualsiasi, curva da
  unire, posizione sulla spline, dati di passaggio ed estremo, in ingresso e in
  `atteso`.
- La CI è verde.
