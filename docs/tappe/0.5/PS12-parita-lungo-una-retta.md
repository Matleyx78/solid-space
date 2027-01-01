# [0.5-PS12] `geom2d`: una spline lungo una retta e l'indice dei lati (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #548
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia forte
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS3a, RS3b e RS4 lo provano attraverso `clipToRegion` (PS3) e
  `nestContours` (PS4)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  («Bands»); non realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS2
  (#516); PS13 (#549)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS14 e PS3, le righe dei
  retini con lati curvi della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** le schede [PS2](PS2-contorni-e-retta.md) e
  [PS13](PS13-archi-di-spline.md), con `loop_sides.hpp` e `spline_arcs.hpp`; le
  schede [PS14](PS14-tagli-e-classi.md) e
  [PS15](PS15-parita-di-un-campione.md), nate dallo stesso pacchetto, che lo
  usano; [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («Prove eseguite»; Decisione, punti 2, 4 e 8); `any_region.hpp` fino a
  «Checking a loop»; `spline_meaning.hpp` e `bernstein.hpp` (0.4)

## File

- `geom2d/src/side_region.hpp`, `geom2d/src/side_region.cpp` (nuovi)
- `geom2d/src/spline_over_line.hpp`, `geom2d/src/spline_over_line.cpp` (nuovi)
- `tests/geom2d/side_region_test.cpp`, `tests/geom2d/spline_over_line_test.cpp`
  (nuovi)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

Con una spline di mezzo contare i tagli non basta: serve una parità che si chiude
**per costruzione** (scheda PS2, «Perché serve»). PS2 dà il contorno come percorso
chiuso esatto e PS13 gli archi esatti delle spline. Qui c'è la base comune della
parità: dove una spline sta sopra, sotto e sulla retta, e quali lati contano per
una domanda. I tagli e le classi lungo un ospite sono di
[PS14](PS14-tagli-e-classi.md), la parità di un campione di
[PS15](PS15-parita-di-un-campione.md).

Il codice della parità era nella #547, al commit
`3af67ab46449b7ea9abbf3c65b78ff76534f3ae8`: circa 1.500 righe, oltre la misura.
Il pacchetto è diviso in tre («Modifiche al piano», 2027-01-01).

## Cosa fare

Nel namespace `solid_space::geom2d::detail`; le intestazioni documentano tutto,
con le prove accanto al codice.

**`spline_over_line.hpp`.** Dagli archi di un tratto di spline (PS13) e da una
retta, i **tratti** intorno agli zeri dell'altezza h, nell'ordine della spline:
un incrocio, un punto esattamente sulla retta con il segno accanto, o un arco che
corre lungo la retta. Fra un tratto e il successivo il segno non cambia, quindi
lungo un contorno chiuso i cambi di segno sono in numero pari.

- **I segni sono esatti**, come quelli dei coefficienti di Bernstein: l'esito è
  quello della spline data e non dipende dai nodi, dal grado o dal verso con cui
  è scritta. Due percorrenze degli stessi punti si annullano sempre (#507;
  `any_region.hpp`, «Curves that share a stretch exactly are shifted together»).
- Un **incrocio** è un punto esatto della retta, con l'errore dichiarato, molto
  sotto δ.
- **I tempi:** un arco si divide solo dove i cambi di segno dei coefficienti sono
  più di uno, e non oltre l'errore di un incrocio. Una spline entro la fascia
  lungo la retta, o con uno zero multiplo, finisce in tempi da retino.

**`side_region.hpp`.** Alcuni contorni presi insieme, con gli archi delle spline
pronti e un indice degli ingombri: visita i lati il cui riquadro interessa,
nell'ordine dei contorni. `isApart()` dice quando un riquadro sta tutto da un
lato di una retta, anche al confine del dominio, dove i riquadri arrotondati
verso l'esterno lo superano di un `double`.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Interfaccia interna:** le intestazioni le usano PS14 e PS15 (piano, «File
  comuni»). Scrivile complete e documentate; chi viene dopo non le cambia.
- **Gli interni** delle tappe 0.2, 0.3 e 0.4, `loop_sides.hpp` e `spline_arcs.hpp`
  si usano senza cambiarli.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, nessuna funzione
  trigonometrica di `<cmath>`.
- File comuni: nessuno.

## Test richiesti

- `spline_over_line_test.cpp`, con valori calcolati a parte: una spline
  attraversata, tangente, mancata di poco; gli zeri ai suoi estremi e dove due
  archi si incontrano; lungo la retta, tutta o in parte; i dati della #506;
  l'errore degli incroci verificato in forma esatta; nodi vicinissimi e pesi
  lontani; il confine del dominio.
- La stessa spline scritta in più modi, anche entro la fascia e con un nodo in
  più: gli stessi cambi di segno.
- Su dati generati in modo deterministico: i segni si susseguono dal primo punto
  all'ultimo, con un incrocio solo dove cambiano.
- Un limite di tempo, come in `spline_pairs_near_test.cpp`, per una spline
  diritta lungo la retta, per una entro 2δ, per una con uno zero multiplo e per
  una con molti archi entro la fascia.
- `side_region_test.cpp`: i lati visitati, con il loro ordine e i loro archi,
  confrontati con i riquadri presi uno a uno; la regione vuota; il confine del
  dominio.

## Fatto quando

- Le due intestazioni danno i tratti e l'indice come sopra, con le prove accanto
  al codice.
- I test di unità passano, limite di tempo compreso.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
