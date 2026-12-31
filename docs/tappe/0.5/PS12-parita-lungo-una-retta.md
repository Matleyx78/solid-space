# [0.5-PS12] `geom2d`: parità lungo una retta e di un campione (interno)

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
- **Sblocca in Tecnigrafo:** niente direttamente; con PS3, le righe dei retini
  con lati curvi della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** le schede [PS2](PS2-contorni-e-retta.md), da cui nasce, e
  [PS13](PS13-archi-di-spline.md), con `loop_sides.hpp` e `spline_arcs.hpp`;
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («Prove eseguite»; Decisione, punti 2, 4 e 8);
  [ADR 0015](../../adr/0015-parti-di-una-curva-dentro-una-regione.md) (le classi
  delle parti); `any_region.hpp` fino a «Checking a loop»; `clipping.hpp` (i tre
  passi); gli interni `region_parts.hpp` e `winding.hpp` (0.3),
  `ellipse_meaning.hpp` (`meetEllipseLine`) e `spline_meaning.hpp` (0.4); le
  schede [PS3](PS3-righe-nella-regione.md), [PS4](PS4-contorni-scelti.md) e
  [PS7](PS7-arrangiamento.md), che lo usano

## File

- `geom2d/src/line_parity.hpp`, `geom2d/src/line_parity.cpp` (nuovi)
- `tests/geom2d/line_parity_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

Con una spline di mezzo contare i tagli non basta: serve una parità che si chiude
**per costruzione** (scheda PS2, «Perché serve»). PS2 dà il contorno come percorso
chiuso esatto e PS13 gli archi esatti delle spline; qui se ne legge la parità.

Il codice è già scritto: era nella #547, con le correzioni del suo giro di
revisione 1 (una spline entro la fascia a qualunque altezza, le percorrenze
ripetute che si annullano, l'errore dei tagli indipendente dai nodi, i campioni
oltre i limiti certificati). Si parte dai tre file com'erano nel commit
`3af67ab46449b7ea9abbf3c65b78ff76534f3ae8` di quella pull request
(`git fetch origin pull/547/head`), che prende già gli archi da `splineArcs()`,
con i loro test. Lì clang-tidy non è stato rieseguito dopo le ultime correzioni a
`line_parity.cpp`.

**Misura.** Quei file hanno circa 1.500 righe di codice, oltre la misura: chi
prende il pacchetto lo divide ancora prima di aprire la pull request, per esempio
fra la retta e il campione, e registra la divisione in «Modifiche al piano».

## Cosa fare

Nomi e firme nel namespace `solid_space::geom2d::detail`; l'intestazione li
documenta, con le prove accanto al codice.

**La retta.** Dato un ospite diritto e una regione di contorni già controllati
(PS2): i **tagli** nell'ordine esatto lungo l'ospite e la **classe** di ogni parte
aperta fra due tagli (dentro, fuori, bordo a sinistra o a destra), come
`RegionParts`.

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
  un'ellisse, un polinomio di Bernstein per ogni arco di una spline;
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
- **Interfaccia interna:** l'intestazione la usano tre pacchetti (piano, «File
  comuni»). Scrivila completa e documentata; chi viene dopo non la cambia.
- **Gli interni** delle tappe 0.2, 0.3 e 0.4, `loop_sides.hpp` e `spline_arcs.hpp`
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

- L'intestazione dà tagli, classi e parità come sopra, con le prove accanto al
  codice.
- I test di unità passano, limite di tempo compreso.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
