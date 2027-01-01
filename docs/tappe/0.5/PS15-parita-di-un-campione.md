# [0.5-PS15] `geom2d`: parità di un campione (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #554
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. Revisione di Codex in fascia forte
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS4 lo provano attraverso `nestContours` (PS4)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  («Bands»); non realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS2
  (#516); PS12 (#548)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS4 e PS10, `-HATCH` della
  0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** le schede [PS12](PS12-parita-lungo-una-retta.md), da cui nasce,
  con `side_region.hpp` e `spline_over_line.hpp`, [PS2](PS2-contorni-e-retta.md),
  con `loop_sides.hpp`, e la scheda sorella [PS14](PS14-tagli-e-classi.md);
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  (Decisione, punti 2, 4 e 8); `any_region.hpp` fino a «Checking a loop»; gli
  interni `winding.hpp` (0.3), `ellipse_meaning.hpp` e `spline_meaning.hpp`
  (0.4); le schede [PS4](PS4-contorni-scelti.md) e [PS7](PS7-arrangiamento.md),
  che lo usano

## File

- `geom2d/src/sample_parity.hpp`, `geom2d/src/sample_parity.cpp` (nuovi)
- `tests/geom2d/sample_parity_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

`nestContours` (PS4) e l'arrangiamento (PS7) chiedono se un punto, un vertice o
una parte di un lato sta dentro una regione, senza mai arrotondarlo.

Il codice è già scritto, con i suoi test: è nella pull request della #548, al
commit `244a25eda4a95c666b416674bfc0a7960533be9e`
(`git fetch origin 244a25eda4a95c666b416674bfc0a7960533be9e`). I test sono i
`SampleParity` di `line_parity_test.cpp`: vanno nel file nuovo. Passano in release
e con ASan/UBSan, e clang-tidy è pulito.

**Misura.** Sono circa 690 righe di codice, poco sopra la misura, e restano un
pacchetto solo: la scelta del punto di una parte aperta si verifica soltanto con la
parità del campione, e dividerli allungherebbe la catena più lunga della tappa.

## Cosa fare

Nomi e firme nel namespace `solid_space::geom2d::detail`; l'intestazione li
documenta, con le prove accanto al codice.

**La parità di un campione** rispetto a una regione (`SideRegion`). Il campione si
dà in una di tre forme:

- un punto in `double` (il punto indicato);
- un punto esatto (`ExactPoint`), o un vertice con il suo riquadro;
- una **parte aperta di un lato**: la curva e i due parametri fra cui sta, esatti
  (anche una radice della forma razionale di un'ellisse, `EllipseRoot`) o in
  intervalli certificati. È la forma di PS4, che giudica una parte fra due
  contatti.

Per una parte aperta il punto lo sceglie questo strumento, a un parametro
**strettamente** fra i due: per una linea, un cerchio o un'ellisse con un numero
diadico fra i due estremi isolati, stretti finché ce n'è uno, e il punto si valuta
in forma esatta; per una spline a un `double` fuori dai due intervalli, con
l'errore garantito. Il criterio: la risposta è certa quando il campione, con il
suo errore, sta fuori da ogni lato; altrimenti si prende un altro parametro della
stessa parte, in un ordine fisso e in numero limitato. Se nessuno è certo, la
parte corre entro la fascia dell'altro contorno e la risposta lo dice, così chi
chiama la tratta come un tratto comune. Fra contorni senza spline e senza
estremi arrotondati questo non succede mai: la parità è esatta.

Con una spline, o vicino a un estremo arrotondato, la fascia è δ =
`kRelativeSplineBand` · N, con N preso **solo** dalle curve e dai punti di quel
giudizio (#506): un altro contorno lontano non la allarga.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Interfaccia interna:** l'intestazione la usano PS4 e PS7 (piano, «File
  comuni»). Scrivila completa e documentata; chi viene dopo non la cambia.
- **Le intestazioni di PS2, PS12 e PS13** e gli interni delle tappe 0.2, 0.3 e 0.4
  si usano senza cambiarli.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, nessuna funzione
  trigonometrica di `<cmath>`.
- File comuni: nessuno.

## Test richiesti

- `sample_parity_test.cpp`, con valori esatti calcolati a parte, nelle tre forme:
  una parte d'ellisse fra due contatti esatti che si arrotondano allo stesso
  `double`; un contorno con due vertici distinti e gli stessi `double`; una parte
  di spline entro la fascia di un altro contorno (la risposta lo dice, in tempo).
- Le proprietà su dati generati in modo deterministico: fuori da ogni ingombro la
  parità è «fuori»; con soli `Circle` e `Polyline`, le stesse risposte di
  `pointStatus()`.
- Un limite di tempo, come in `spline_pairs_near_test.cpp`, per la parte entro la
  fascia.
- Il confronto fra le classi delle parti di un ospite e la parità dei loro punti di
  mezzo (`PartsAgreeWithSamples`) usa anche PS14: lo aggiunge, nel suo file di
  test, quello dei due pacchetti che trova l'altro già in `main`.

## Fatto quando

- L'intestazione dà la parità come sopra, con le prove accanto al codice.
- I test di unità passano, limite di tempo compreso.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
