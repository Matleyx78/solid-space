# [0.5-PS14] `geom2d`: tagli e classi lungo una retta (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #553
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. Revisione di Codex in fascia forte
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS3a e RS3b lo provano attraverso `clipToRegion` (PS3)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  («Bands»); non realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS2
  (#516); PS12 (#548)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS3, le righe dei retini
  con lati curvi della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** le schede [PS12](PS12-parita-lungo-una-retta.md), da cui nasce,
  con `side_region.hpp` e `spline_over_line.hpp`, [PS2](PS2-contorni-e-retta.md),
  con `loop_sides.hpp`, e la scheda sorella
  [PS15](PS15-parita-di-un-campione.md);
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («Prove eseguite»; Decisione, punti 2, 4 e 8);
  [ADR 0015](../../adr/0015-parti-di-una-curva-dentro-una-regione.md) (le classi
  delle parti); `any_region.hpp` fino a «Checking a loop»; `clipping.hpp` (i tre
  passi); gli interni `region_parts.hpp` (0.3) ed `ellipse_meaning.hpp`
  (`meetEllipseLine`, 0.4); le schede [PS3](PS3-righe-nella-regione.md) e
  [PS7](PS7-arrangiamento.md), che lo usano

## File

- `geom2d/src/line_parity.hpp`, `geom2d/src/line_parity.cpp` (nuovi)
- `tests/geom2d/line_parity_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

È la parità lungo un ospite, per `clipToRegion`: PS12 dà i segni di una spline e
i lati che contano, qui si compongono con quelli degli altri lati.

Il codice è già scritto, con i suoi test: è nella pull request della #548, al
commit `244a25eda4a95c666b416674bfc0a7960533be9e`
(`git fetch origin 244a25eda4a95c666b416674bfc0a7960533be9e`), circa 360 righe. Lì
`line_parity_test.cpp` contiene anche i test del campione (`SampleParity`), che
sono di PS15. I test passano in release e con ASan/UBSan, e clang-tidy è pulito.

## Cosa fare

Nomi e firme nel namespace `solid_space::geom2d::detail`; l'intestazione li
documenta, con le prove accanto al codice.

**`lineParts()`.** Dato un ospite diritto e una regione (`SideRegion`): i
**tagli** nell'ordine esatto lungo l'ospite e la **classe** di ogni parte aperta
fra due tagli (dentro, fuori, bordo a sinistra o a destra), come `RegionParts`.

- Il **segno in ogni vertice si decide una volta sola** e vale per i due lati che
  vi arrivano: lungo un contorno chiuso i cambi di segno sono sempre in numero
  pari, e nessun tratto resta aperto.
- Le classi si leggono dalla parità **appena a sinistra e appena a destra** della
  retta: dentro quando sono dispari entrambe, bordo quando lo è una sola. Vertici,
  tangenze e lati lungo la retta seguono senza casi a parte.

**Esatto e arrotondato** («Bands», #506):

- senza spline e senza estremi arrotondati ogni decisione è **esatta**, tangenze
  all'ellisse comprese, e due tagli uguali si riconoscono con il confronto esatto;
- l'incrocio con una spline ha l'errore di `LineCrossing`. Due incroci che possono
  essere lo stesso vanno in un posto solo, così un tratto comune si sposta insieme
  e le sue percorrenze si annullano o si sommano, comunque siano scritte (#507);
- un contorno lontano non cambia niente.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Interfaccia interna:** l'intestazione la usano PS3 e PS7 (piano, «File
  comuni»). Scrivila completa e documentata; chi viene dopo non la cambia.
- **Le intestazioni di PS2, PS12 e PS13** e gli interni delle tappe 0.2, 0.3 e 0.4
  si usano senza cambiarli.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, nessuna funzione
  trigonometrica di `<cmath>`.
- File comuni: nessuno.

## Test richiesti

- `line_parity_test.cpp`, con valori esatti calcolati a parte: la retta per un
  vertice (con un vuoto, senza, da dentro, da fuori), lungo un lato e lungo una
  giunzione, tangente a un'ellisse dai due lati, per il punto in cui un contorno
  si incrocia, su due contorni uguali (nessuna parte dentro); una spline
  tangente (uno o due tratti, mai aperti); i dati della #506, con e senza
  l'ellisse lontana.
- Due contorni con gli stessi punti e nodi diversi, anche con una spline entro la
  fascia lungo la retta: nessuna parte dentro.
- Le proprietà su dati generati in modo deterministico: fuori da ogni ingombro
  la parità è «fuori»; ruotare il primo lato, invertire il verso o permutare i
  contorni non cambia le decisioni; con soli `Circle` e `Polyline`, le stesse
  classi di `regionParts()`.
- Un limite di tempo, come in `spline_pairs_near_test.cpp`, per una spline
  diritta lungo la retta e per una entro 2δ.
- Il confronto fra le classi delle parti e la parità dei loro punti di mezzo
  (`PartsAgreeWithSamples`) usa anche PS15: lo aggiunge, nel suo file di test,
  quello dei due pacchetti che trova l'altro già in `main`.

## Fatto quando

- L'intestazione dà tagli e classi come sopra, con le prove accanto al codice.
- I test di unità passano, limite di tempo compreso.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
