# [0.5-PS2] `geom2d`: contorni con lati curvi e parità lungo una retta (interno)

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
- **Sblocca in Tecnigrafo:** niente direttamente; con PS3, le righe dei retini
  con lati curvi della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («Prove eseguite»; Decisione, punti 2, 4 e 8);
  [ADR 0015](../../adr/0015-parti-di-una-curva-dentro-una-regione.md) (le classi
  delle parti); `any_region.hpp` fino a «Checking a loop»; `clipping.hpp` (i tre
  passi); gli interni `region_parts.hpp` e `winding.hpp` (0.3),
  `ellipse_meaning.hpp` (`meetEllipseLine`), `spline_meaning.hpp` e
  `bernstein.hpp` (0.4); le schede [PS3](PS3-righe-nella-regione.md),
  [PS4](PS4-contorni-scelti.md) e [PS7](PS7-arrangiamento.md), che lo usano

## File

- `geom2d/src/loop_sides.hpp`, `geom2d/src/loop_sides.cpp` (nuovi: il contorno)
- `geom2d/src/line_parity.hpp`, `geom2d/src/line_parity.cpp` (nuovi: la retta)
- `tests/geom2d/loop_sides_test.cpp`, `tests/geom2d/line_parity_test.cpp` (nuovi)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

Con una spline di mezzo contare i tagli non basta: una riga per il vertice
(15; 30) di H1 a 120° ne incontra uno solo, e chi alterna dentro e fuori la
lascerebbe aperta (ADR 0026, «Prove eseguite»). Serve una parità che si chiude
**per costruzione**, anche dove i lati non combaciano al bit. È la parte
delicata di `clipToRegion` e di `nestContours`, e la usa anche l'arrangiamento.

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
- l'ingombro di ogni lato, che lo contiene.

Le percorrenze ripetute restano tutte: due lati uguali si annullano nella
parità (#507).

La sequenza si costruisce anche **senza un `AnyLoop`**: PS7 dà direttamente i
lati di un contorno di pezzi (curva, tratto di parametri con gli estremi esatti o
in intervalli certificati, verso) e i loro vertici, senza passare da `double`.

**`line_parity.hpp`, la retta.** Dato un ospite diritto e una regione di
contorni già controllati: i **tagli** nell'ordine esatto lungo l'ospite e la
**classe** di ogni parte aperta fra due tagli (dentro, fuori, bordo a sinistra o
a destra), come `RegionParts`.

**La parità di un campione**, con la stessa macchina, senza mai arrotondarlo. Il
campione si dà in una di tre forme:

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

La strada proposta, da confermare o cambiare con il perché nel commento:

- per ogni lato l'altezza sulla retta, h, è una funzione del parametro: lineare
  per un segmento, di secondo grado nella forma esatta per un cerchio o
  un'ellisse, un polinomio di Bernstein con coefficienti a intervalli per ogni
  arco di una spline;
- il **segno in ogni vertice si decide una volta sola** e vale per i due lati
  che vi arrivano: lungo un contorno chiuso i cambi di segno sono allora sempre
  in numero pari, e nessun tratto resta aperto;
- le classi si leggono dalla parità **appena a sinistra e appena a destra**
  della retta (gli zeri di h presi una volta positivi e una volta negativi):
  dentro quando lo sono entrambe, bordo quando lo è una sola. Vertici, tangenze
  e lati lungo la retta seguono senza casi a parte.

**Esatto e fascia** («Bands», #506):

- senza spline e senza estremi arrotondati ogni decisione è **esatta**,
  tangenze all'ellisse comprese, e due tagli uguali si riconoscono con il
  confronto esatto;
- con una spline, o vicino a un estremo arrotondato, la fascia è δ =
  `kRelativeSplineBand` · N, con N preso **solo** dalle curve e dai punti di
  quel giudizio: un altro contorno lontano non la allarga;
- dentro la fascia l'esito è libero ma coerente: è quello dei dati spostati, con
  tratti disgiunti, in ordine e di lunghezza positiva.

Una spline con un arco che sta tutto entro la fascia lungo la retta deve finire
in tempi da retino: niente suddivisioni fino al fondo (`bernstein.hpp`, «The
end»).

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **Interfaccia interna:** le due intestazioni le usano tre pacchetti (piano,
  «File comuni»). Scrivile complete e documentate; chi viene dopo non le cambia.
- **Gli interni** delle tappe 0.2, 0.3 e 0.4 si usano senza cambiarli.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, nessuna funzione
  trigonometrica di `<cmath>`.
- File comuni: nessuno. Se il pacchetto supera la misura, si divide fra le due
  intestazioni, con una riga in «Modifiche al piano».

## Test richiesti

- `loop_sides_test.cpp`: ogni diagnosi e il loro ordine; un pezzo-punto in mezzo
  (la giunzione unisce i pezzi rimasti); un pezzo solo aperto e uno chiuso;
  l'elenco vuoto; un pezzo invertito; una giunzione lunga.
- `line_parity_test.cpp`, con valori esatti calcolati a parte: la retta per un
  vertice (con un vuoto, senza, da dentro, da fuori), lungo un lato e lungo una
  giunzione, tangente a un'ellisse dai due lati, per il punto in cui un contorno
  si incrocia, su due contorni uguali (nessuna parte dentro); una spline
  tangente (uno o due tratti, mai aperti); i dati della #506, con e senza
  l'ellisse lontana.
- Il campione nelle tre forme: una parte d'ellisse fra due contatti esatti che si
  arrotondano allo stesso `double`; un contorno con due vertici distinti e gli
  stessi `double`; una parte di spline entro la fascia di un altro contorno (la
  risposta lo dice, in tempo).
- Le proprietà su dati generati in modo deterministico: fuori da ogni ingombro
  la parità è «fuori»; ruotare il primo lato, invertire il verso o permutare i
  contorni non cambia le decisioni non libere; con soli `Circle` e `Polyline`,
  le stesse classi di `regionParts()`.
- Un limite di tempo, come in `spline_pairs_near_test.cpp`, per una spline
  diritta lungo la retta e per una entro 2δ.

## Fatto quando

- Le due intestazioni danno contorno, tagli, classi e parità come sopra, con le
  prove accanto al codice.
- I test di unità passano, limite di tempo compreso.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
