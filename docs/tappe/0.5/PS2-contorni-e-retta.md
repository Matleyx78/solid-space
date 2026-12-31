# [0.5-PS2] `geom2d`: contorni con lati curvi (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #516
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia forte
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS3a, RS3b e RS4 lo provano attraverso `clipToRegion` (PS3) e
  `nestContours` (PS4)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  («Bands», «Checking a loop», `CurveLoop`); non realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS13, PS12 e PS3, le righe
  dei retini con lati curvi della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** le schede [PS13](PS13-archi-di-spline.md) e
  [PS12](PS12-parita-lungo-una-retta.md), nate dallo stesso pacchetto; [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («Prove eseguite»; Decisione, punti 2, 4 e 8); `any_region.hpp` fino a
  «Checking a loop»; gli interni `region_parts.hpp` e `winding.hpp` (0.3),
  `ellipse_meaning.hpp` e `spline_meaning.hpp` (0.4); le schede
  [PS3](PS3-righe-nella-regione.md), [PS4](PS4-contorni-scelti.md) e
  [PS7](PS7-arrangiamento.md), che lo usano

## File

- `geom2d/src/loop_sides.hpp`, `geom2d/src/loop_sides.cpp` (nuovi)
- `tests/geom2d/loop_sides_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

Con una spline di mezzo contare i tagli non basta: una riga per il vertice
(15; 30) di H1 a 120° ne incontra uno solo, e chi alterna dentro e fuori la
lascerebbe aperta (ADR 0026, «Prove eseguite»). Serve una parità che si chiude
**per costruzione**, anche dove i lati non combaciano al bit. È la parte
delicata di `clipToRegion` e di `nestContours`, e la usa anche l'arrangiamento.
Qui se ne fa il primo pezzo, il contorno come percorso chiuso esatto; gli archi
esatti delle spline sono di [PS13](PS13-archi-di-spline.md) e la parità di
[PS12](PS12-parita-lungo-una-retta.md).

## Cosa fare

Nomi e firme li fissi tu, nel namespace `solid_space::geom2d::detail`;
l'intestazione li documenta, con le prove accanto al codice.

**`loop_sides.hpp`, il contorno.** Da un `AnyLoop`:

- il **controllo** di «Checking a loop»: pezzo per pezzo nell'ordine, il primo
  `invalidValue` o `outOfDomain` decide; `outOfDomain` anche per un punto del
  cerchio o dell'ellisse interi che portano il pezzo; i pezzi che sono
  esattamente un punto si tolgono, senza diventare un angolo;
  `degenerateCurve` se non ne resta nessuno;
- la **sequenza dei lati** nel verso del contorno: ogni pezzo con il suo verso,
  e le **giunzioni** come segmenti fra estremi diversi, compresa quella che
  chiude un pezzo solo. Gli estremi sono quelli di `endpoints()`;
- i **vertici**, condivisi dai due lati che vi si incontrano. Un vertice ha
  un'**identità** (un indice) e una posizione in una di due forme: esatta
  (`ExactPoint`; i `double` dei dati e di `endpoints()` lo sono) o un riquadro
  certificato, per i vertici che PS7 costruisce. Due vertici diversi restano
  diversi anche se si arrotondano allo stesso `double`: nessuna decisione li
  confronta per coordinate arrotondate;
- l'ingombro di ogni lato, che lo contiene. Di una spline il lato tiene i due
  parametri, da cui PS13 prepara gli archi.

Le percorrenze ripetute restano tutte: due lati uguali si annullano nella
parità (#507).

La sequenza si costruisce anche **senza un `AnyLoop`**: PS7 dà direttamente i
lati di un contorno di pezzi (curva, tratto di parametri con gli estremi esatti o
in intervalli certificati, verso) e i loro vertici, senza passare da `double`.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Interfaccia interna:** l'intestazione la usano cinque pacchetti (piano, «File
  comuni»). Scrivila completa e documentata; chi viene dopo non la cambia.
- **Gli interni** delle tappe 0.2, 0.3 e 0.4 si usano senza cambiarli.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, nessuna funzione
  trigonometrica di `<cmath>`.
- File comuni: nessuno. Il pacchetto superava la misura ed è diviso in tre, con
  PS13 e PS12, un'intestazione per ciascuno («Modifiche al piano», 2026-12-31).

## Test richiesti

- `loop_sides_test.cpp`: ogni diagnosi e il loro ordine; un pezzo-punto in mezzo
  (la giunzione unisce i pezzi rimasti); un pezzo solo aperto e uno chiuso;
  l'elenco vuoto; un pezzo invertito; una giunzione lunga; l'ingombro di una
  spline con più intervalli di nodi.

## Fatto quando

- L'intestazione dà il contorno come sopra, con le prove accanto al codice.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
