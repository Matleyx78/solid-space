# [0.5-PS13] `geom2d`: archi esatti di una spline (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #549
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno medio. Revisione di Codex in fascia forte
- **Impegno:** medio
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS3a, RS3b e RS4 lo provano attraverso la parità di PS12
- **Contratto:** nessuna intestazione pubblica; non realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS2
  (#516)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS12 e PS3, le righe dei
  retini con lati curvi della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** le schede [PS2](PS2-contorni-e-retta.md), da cui nasce, e
  [PS12](PS12-parita-lungo-una-retta.md), che lo usa;
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md) (Decisione,
  punti 2, 4 e 8); gli interni `loop_sides.hpp` (PS2) e `spline_meaning.hpp`
  (0.4)

## File

- `geom2d/src/spline_arcs.hpp`, `geom2d/src/spline_arcs.cpp` (nuovi)
- `tests/geom2d/spline_arcs_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

La parità di PS12 legge i segni di una spline dai suoi archi di Bézier. Quelli di
`SplineMeaning` sono intervalli, che dipendono dai nodi e dal verso: due
percorrenze dello stesso arco darebbero tagli diversi, e non si annullerebbero
(#507). Qui gli archi sono esatti e scritti in un modo solo.

Il codice è già scritto, con i suoi test: era nella #547 (PS2), con la correzione
del giro di revisione 2 (il verso si sceglie sui punti di controllo esatti, non
sui coefficienti arrotondati). Si parte dai tre file com'erano nel commit
`3af67ab46449b7ea9abbf3c65b78ff76534f3ae8` di quella pull request
(`git fetch origin pull/547/head`). Lì clang-tidy non è stato eseguito sui tre
file.

## Cosa fare

Nel namespace `solid_space::geom2d::detail`; l'intestazione documenta tutto, con
le prove accanto al codice.

**`splineArcs()`.** Da una spline preparata e due parametri, gli archi del tratto,
uno per ogni intervallo di nodi, nell'ordine del parametro. Per un lato di un
contorno i due parametri sono quelli di `LoopSide`. Di ogni arco:

- i **punti di controllo esatti** in coordinate omogenee, a meno di un fattore
  positivo comune;
- i **coefficienti**, gli stessi divisi per il peso maggiore e arrotondati
  correttamente, con il raggio dell'errore;
- se è razionale, se il suo parametro corre contro quello della spline, un
  riquadro che lo contiene e un limite superiore della velocità.

**Un modo solo.** Lo stesso arco ha gli stessi coefficienti, raggi compresi, bit
per bit, qualunque siano i nodi, il fattore comune dei pesi e il verso in cui la
spline è data. Dei due ordini dei punti di controllo si tiene il minore, con un
confronto **esatto**: due punti diversi possono arrotondarsi agli stessi `double`.

**`boxOfControls()`.** Il riquadro di alcuni punti di controllo, che PS12 usa
anche sulle metà di un arco.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Interfaccia interna:** l'intestazione la usa PS12 (piano, «File comuni»).
  Scrivila completa e documentata; chi viene dopo non la cambia.
- **Gli interni** delle tappe 0.2, 0.3 e 0.4 e `loop_sides.hpp` si usano senza
  cambiarli.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, nessuna funzione
  trigonometrica di `<cmath>`.
- File comuni: nessuno.

## Test richiesti

- `spline_arcs_test.cpp`, con valori calcolati a parte: un tratto dentro un
  intervallo di nodi; una spline con più intervalli; il tratto vuoto.
- Lo stesso arco con altri nodi, anche vicinissimi, con i pesi moltiplicati per un
  fattore comune e nell'altro verso, anche razionale: stessi coefficienti, raggi
  compresi.
- Due punti di controllo estremi che si arrotondano agli stessi `double`: la
  quadratica di nodi `{-2,-1,0,1,2,3}` e punti `(2,0), (2,8), (2+2^-51,0)`, nei
  due versi.

## Fatto quando

- L'intestazione dà gli archi come sopra, con le prove accanto al codice.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
