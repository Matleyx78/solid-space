# [0.5-PS4] `geom2d`: `nestContours` con lati di ellissi e spline

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #524
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata, in
  fascia forte, sulle tangenze esatte fra ellissi e sul conflitto `same`
- **Impegno:** alto
- **Riferimenti:** issue `[0.5-RS4]` (#523), agente claude, fascia forte
- **Contratto:** `geom2d/include/solid_space/geom2d/any_region.hpp`
  (`nestContours`); usa `boundary.hpp` (`ContourNesting`)
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS1
  (#515); PS2 (#516); PS15 (#554); RS4 (#523)
- **Sblocca in Tecnigrafo:** `-HATCH` con contorni scelti come oggetti (0.8.5),
  insieme a PS10
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  (Decisione, punti 3, 4 e 7); [ADR 0014](../../adr/0014-contorno-e-isole-di-una-regione.md),
  punto 7; `any_region.hpp` (`nestContours`); `boundary.hpp` (`nestContours`);
  le schede [PS2](PS2-contorni-e-retta.md) e
  [PS15](PS15-parita-di-un-campione.md) e le loro intestazioni, con
  `side_region.hpp` ([PS12](PS12-parita-lungo-una-retta.md));
  `geom2d/src/any_pairs.hpp` (`intersectPair`) e `nest_contours.cpp`

## File

- `geom2d/src/any_nest_contours.cpp` (nuovo)
- `tests/geom2d/any_nest_contours_test.cpp` (nuovo)
- `tests/corpus/esegui/op_any_nest_contours.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.5-RS4.txt`

Nessun `CMakeLists.txt`; `nest_contours.cpp` e `op_nest_contours.cpp` non si
toccano.

## Cosa fare

Realizzare, senza cambiarla:

```cpp
[[nodiscard]] ContourNesting nestContours(std::span<const AnyLoop> contours);
```

- **Senza `CurveLoop`**: la funzione di `boundary.hpp`, bit per bit.
- **Altrimenti**, per ogni coppia con gli ingombri che si toccano: i punti e i
  tratti comuni dei loro lati (`intersectPair`, giunzioni comprese) dividono
  ciascun contorno in parti; di ogni parte che non corre sull'altro contorno si
  decide dentro o fuori con la parità di PS15, dandole **la parte aperta** (il lato
  e i due contatti nella forma esatta di `PairIntersection`, o i loro intervalli)
  e mai un punto arrotondato. Da lì le definizioni di
  `boundary.hpp`: racchiude, `crossing`, `same`, né l'uno né l'altro. Senza
  contatti basta un punto per contorno.
- **Esatto fra contorni senza spline e senza estremi arrotondati** (ellissi
  intere, cerchi, polilinee), tangenze comprese: il punto con cui si giudica una
  parte sta strettamente fra due contatti, ordinati in modo esatto lungo il
  lato. Con una spline o un estremo arrotondato vale la fascia locale (#506).
- **`same`** è lo stesso insieme di punti, comunque sia scritto: la stessa
  ellisse con un inizio diverso, un `CurveLoop` di segmenti e la polilinea
  uguale, due spline con esattamente gli stessi punti. Le percorrenze ripetute
  contano per l'interno (#507), non per l'insieme dei punti.
- **Simmetria**: scambiare due contorni scambia i loro posti e basta.
- **Tempi**: due spline uguali o vicine rispondono in millisecondi, come
  `intersect` dopo la #466.

### Casi di verifica (per RS4)

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `anyNestContours` | `contorni` (elenco di contorni qualsiasi, forma di PS1) | `profondita`, `conflitti`, `scartati`, con le chiavi di `nestContours` ([PS10 della 0.3](../0.3/PS10-contorni-scelti.md)) |

L'operazione chiama la funzione anche con i contorni in ordine inverso e fa
fallire il caso se le risposte cambiano, come `op_nest_contours.cpp`. In un caso
nella fascia si scrivono solo le chiavi che valgono per ogni scelta.

**RS4** (fascia forte; decisioni con `fractions`, o `mpmath` con le spline),
una ventina di casi, copre almeno:

- H3 e H4 di `autocad-retini-curvi` (RS0): rettangolo ed ellisse intera, scritta
  con parametri uguali e con il finale 6,283185307179585 del file; rettangolo e
  spline chiusa: profondità 0 e 1; un'ellisse e una spline una nell'altra, tre
  livelli;
- due ellissi intere tangenti da dentro (racchiusa) e da fuori (fuori), con dati
  in cui la tangenza è esatta nei `double`, e a un `double` di distanza; che si
  attraversano in due e in quattro punti; un'ellisse tangente a un lato del
  rettangolo;
- `same`: la stessa ellisse con inizi diversi; un cerchio e l'ellisse di
  rapporto 1; la stessa spline con un nodo in più, con dati in cui i punti di
  controllo nuovi sono esatti; una polilinea e il `CurveLoop` dei suoi lati; i
  due contorni uguali della #507;
- due spline con un tratto in comune; una spline tangente (nella fascia: solo
  ciò che è fissato);
- un contorno che si incrocia (l'interno è pari-dispari); uno chiuso da una
  giunzione lunga che attraversa l'altro; due ellissi con due contatti esatti
  distinti che si arrotondano allo stesso `double`;
- scarti in mezzo ai buoni, con indice, diagnosi e profondità assente; elenco
  vuoto; un caso della 0.3 ripetuto con lo stesso risultato.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` e `boundary.hpp` non cambiano, commenti
  compresi. Se qualcosa manca o non torna, fermati come dice AGENTS.md.
- **Le intestazioni di PS2, PS12 e PS15** e gli interni delle tappe chiuse si usano senza
  cambiarli.
- **Determinismo** (ADR 0026, punto 10).
- File comuni: nessuno; cancelli solo il file dei tuoi riferimenti.

## Test richiesti

- `any_nest_contours_test.cpp`, su dati generati in modo deterministico: con
  soli contorni della 0.3 lo stesso risultato; permutare i contorni permuta le
  risposte; ruotare il primo pezzo o invertire un contorno non cambia niente;
  ellissi omotetiche annidate danno profondità 0, 1, 2, …
- Un limite di tempo per due contorni con spline uguali, vicine e sovrapposte in
  parte, come in `spline_pairs_near_test.cpp`.
- I casi di RS4 passano.

## Fatto quando

- `nestContours` è realizzata come dichiara `any_region.hpp`.
- I casi di `[0.5-RS4]` passano e il loro file è cancellato da `in-attesa/`.
- Il job del determinismo e la CI sono verdi.

## Prova a secco dei riferimenti

H3, il rettangolo `90` e l'ellisse `91` con il parametro finale del file:

```json
{ "versione": 1, "id": "contorni-curvi-h3-rettangolo-ed-ellisse", "componente": "geom2d",
  "ingresso": { "operazione": "anyNestContours",
    "contorni": [
      { "vertici": [[210, 5, 0], [290, 5, 0], [290, 60, 0], [210, 60, 0]], "chiusa": true },
      { "lati": [ { "ellisse": { "centro": [250, 32], "asse_maggiore": [20, 0],
                                 "rapporto": 0.45, "parametro_iniziale": 0,
                                 "parametro_finale": 6.283185307179585 } } ] } ] } }
```

- **Strumenti:** il contorno qualsiasi di PS1, in «Dipende da» di RS4; il
  validatore di `main`. Il file lo registra RS0.
- **Dipendenze:** PS2, PS15; `intersectPair` è in `main`.
- **Regole già scritte:** le definizioni di `boundary.hpp`, la fascia (#506),
  `same` (#507; `any_region.hpp`).
- **Risposte condivise:** nessuna: i casi di `nestContours` della 0.3 non
  cambiano.
