# [0.5-PS1] Formato dei casi: contorni con lati curvi

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #515
- **Difficoltà:** facile
- **Agente:** codex
- **Modello e impegno:** leggero; impegno medio. Revisione di Claude in fascia
  leggera
- **Impegno:** medio
- **Riferimenti:** non servono: infrastruttura dei casi (onda 0), provata dai
  suoi test; non cambia nessun comportamento
- **Contratto:** usa i tipi `CurveLoopPiece`, `CurveLoop` e `AnyLoop` (non le
  funzioni) di `geom2d/include/solid_space/geom2d/any_region.hpp`
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa)
- **Sblocca in Tecnigrafo:** niente direttamente; tutti i riferimenti della
  tappa tranne RS0 ne dipendono
- **Componente:** l'archivio dei casi (`tests/corpus/`)
- **Da leggere:** [tests/corpus/README.md](../../../tests/corpus/README.md)
  («Dati del piano», «Esecuzione»); `tests/corpus/esegui/any_curve_data.hpp`,
  `ellipse_data.hpp`, `spline_data.hpp`, `plane_data.hpp` e `value.hpp`;
  `any_region.hpp`, solo i tipi

## File

- `tests/corpus/esegui/any_region_data.hpp` (nuovo, senza `.cpp`)
- `tests/corpus/esegui/value_test.cpp` (i test delle letture e delle scritture)
- `tests/corpus/README.md`, sezione «Dati del piano»

Nessun `CMakeLists.txt`; le altre intestazioni dei dati non si toccano. Nessun
caso e nessuna operazione dei casi: le operazioni le scrive ogni pacchetto di
lavoro, con queste letture.

## Cosa fare

Le letture e le scritture dei dati della tappa, funzioni `inline` nel namespace
`solid_space::corpus`, come `any_curve_data.hpp` della 0.4. Ogni dato sbagliato
fa fallire il caso con un messaggio che dice la chiave. Le forme si scrivono
anche nella tabella del README, «Dati del piano». Due tipi nuovi:

| Dato | Forma | Lettura | Scrittura |
|---|---|---|---|
| contorno a lati (`CurveLoop`) | `{"lati": [lato, …]}`; un lato è una curva qualsiasi (forma della 0.4, anche `cerchio`) con accanto `"invertito": booleano` (falso se manca). L'elenco può essere vuoto: è un dato valido del formato, che la funzione poi scarta | `readCurveLoop` | `writeCurveLoop` |
| contorno qualsiasi (`AnyLoop`) | `{"cerchio": …}`, una polilinea `{"vertici": …, "chiusa": true}`, oppure un contorno a lati | `readAnyLoop` | `writeAnyLoop` |

In scrittura `invertito` c'è sempre, anche falso, e i `double` di ogni lato si
scrivono con le chiavi dell'ingresso, così un caso può confrontarli esatti
(dati copiati) o approssimati. Servono anche `writeEllipse` e `writeAnyCurve`,
che mancano: stanno in `any_region_data.hpp`.

I risultati di `detectBoundary` (origini, profondità, estremi liberi) hanno già
le loro chiavi in `op_boundary.cpp`: le riscrive l'operazione di
[PS10](PS10-contorno-da-un-punto.md), non questo pacchetto.

Esempio di ingresso, il contorno di H1 come lo scrive il retino (`HATCH` `9B`):

```json
{ "lati": [
  { "ellisse": { "centro": [40, 30], "asse_maggiore": [25, 0], "rapporto": 0.48,
                 "parametro_iniziale": 0, "parametro_finale": 3.141592653589792 },
    "invertito": false },
  { "segmento": { "inizio": [15, 30], "fine": [65, 30] } } ] }
```

## Regole della tappa che valgono qui

- Nessuna funzione di `any_region.hpp` si chiama, nemmeno `toAnyLoop`: solo i
  tipi. Così il pacchetto compila con le sole intestazioni.
- Le chiavi sono in italiano, i nomi degli enumeratori come nel C++.
- File comuni: nessuno.

## Test richiesti

- In `value_test.cpp`: ogni lettura con un esempio valido (tutti i tipi di
  lato, un lato invertito, l'elenco vuoto) e con un dato sbagliato (lato con due
  curve o senza, chiave sconosciuta, `invertito` non booleano, contorno con
  `cerchio` e `lati` insieme); ogni scrittura riletta dà gli stessi `double`,
  anche in esadecimale.
- `python3 tests/corpus/valida_corpus.py` resta verde (nessun caso nuovo).

## Fatto quando

- Le letture e le scritture della tabella esistono, con i test.
- Il README del corpus documenta contorno a lati e contorno qualsiasi, in
  ingresso e in `atteso`.
- La CI è verde.
