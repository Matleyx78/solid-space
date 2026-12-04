# ADR 0022: Tangenti, perpendicolari, curve parallele e raccordi con ellissi e spline

- **Stato:** Accettato
- **Data:** 2026-12-01
- **Corretto:** 2026-12-01 — decisioni della revisione del contratto
  (#333): fascia della parallela sui punti rimossi e sui loro confini, con la
  parallela regolare obbligatoria (#347); cuspide dentro uno span come
  spigolo (#348); dominio dei pezzi deciso sui pezzi esatti (#349) e del
  raccordo misto sui dati, punto m compreso (#353), ingressi fuori dall'uso
  reale; tratti di soluzioni in `tangentsFrom` e `perpendicularFeet`, con il
  tipo `SplineSolutions` (#350); lato a uno spigolo (#351); fasce del
  raccordo decisione per decisione (#352); parte da tenere a raggio zero su
  un'ellisse intera e su una spline chiusa (#355); uno spigolo non è un
  piede (#363). Dove il testo sotto dice altro valgono `free_offset.hpp` e
  `any_tangency.hpp`.
- **Corretto:** 2026-12-03 — raccordi di AutoCAD diversi dal contratto (#431):
  `fillet` non cambia; F2 e F4 di `autocad-curve-modifica` e F2, F4 e F5 di
  `autocad-curve-modifica-2` hanno nei riferimenti il risultato del contratto.
- **Corretto:** 2026-12-04 — centro di F2 di `autocad-curve-modifica` e arco
  di F1 di `autocad-curve-modifica-2` (#450): `fillet` non cambia; il primo è
  il candidato scelto da `tangentCircleNear()`, il secondo è l'arco corto.
- **Richiesta:** #328 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1079
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4, per Tecnigrafo 0.8.2 (scheda da scrivere all'apertura)

## Richiesta

In AutoCAD l'`OFFSET` di un'ellisse o di una spline è una spline
approssimata, `FILLET` raccorda un'ellisse o una spline con una linea, un arco
o un'altra di queste curve, e gli snap *Tangente* e *Perpendicolare*
funzionano sulla spline. In Tecnigrafo niente di questo c'è. La richiesta
chiede i punti di tangenza e i piedi delle perpendicolari da un punto a una
spline, la curva parallela di ellissi, archi d'ellisse e spline come spline
entro una tolleranza dichiarata, con gli esiti «non resta niente» e «non si
può», e i raccordi con ellissi e spline. Il testo completo è nella issue #328;
blocca PT13, PT19 e PT20 della 0.8.2 di Tecnigrafo.

## Valutazione

- **Spetta a solid-space.** Tangenze, curve parallele e raccordi sono
  costruzioni e decisioni del piano, compito di `geom2d`
  ([ADR 0008](0008-componente-geom2d.md)); l'ADR 0060 di Tecnigrafo, punti 2,
  3 e 9, le chiede qui.
- **Esiti 1 e 2 esclusi da un vincolo già preso:** `geom2d` compila senza
  OCCT ([ADR 0008](0008-componente-geom2d.md), punto 4; ADR 0030 di
  Tecnigrafo, punto 5; [ADR 0007](0007-tappe-su-richiesta.md), punto 8).
- **Esito 3**, in `geom2d`, con due intestazioni nuove. Nessuna dipendenza
  nuova.
- **La parallela non è esatta per natura.** La parallela di un'ellisse è una
  curva di grado 8, quella di una spline non è una spline: AutoCAD la
  approssima con una spline e il contratto fa lo stesso, con una tolleranza
  dichiarata. Le decisioni della parallela (quanti pezzi, che cosa si toglie)
  e quelle dei raccordi con un'ellisse dipendono dagli autoincroci e dalle
  intersezioni di quella curva di grado 8, oltre lo strumento esatto di
  quarto grado della 0.3. Per questo il responsabile ha deciso il 2026-12-01
  (scelta 6) che la **fascia** della spline ([ADR 0019](0019-spline-nel-piano.md),
  punto 4) vale anche per queste decisioni dell'ellisse; le intersezioni
  dell'ellisse restano esatte ([ADR 0021](0021-intersezioni-e-tagli-con-ellissi-e-spline.md)).
- **Su che cosa si basa:** il testo della richiesta; gli ADR 0059 e 0060 e il
  piano della 0.8.2 di Tecnigrafo (da `main`, `34e8a1d`); la guida
  `docs/tappe/0.8.2/dxf-di-prova.md` di Tecnigrafo e le descrizioni delle pull
  request 5–13 e 26–30 di `Matleyx78/dxf-test-file`; per i metodi, G. Elber,
  I.-K. Lee, M.-S. Kim, *Comparing offset curve approximation methods* (IEEE
  CG&A, 1997), citato come documentazione e non come codice. Dai file:
  - **`OFFSET`** dà sempre spline di grado 3, non razionali e non periodiche,
    con nodi agganciati e nodi interni doppi (C1), sull'intervallo dei
    parametri della sorgente: O1 di `autocad-curve-modifica` (ellisse
    intera, 64 punti di controllo, nodi da 0 a 2π, chiusa con `70` 9), O2
    (arco d'ellisse, 12, nodi da 0,9649 a 2,4033, i parametri dell'arco), O3
    (spline, 44); in `autocad-curve-modifica-2` O1 (spline chiusa: chiusa e
    agganciata, `70` 9, 54 punti, nodi da 0 a 117,7319 come la sorgente), O2
    (razionale: esce non razionale, 60), O3 (grado 2: esce di grado 3, 90),
    O4 (*Through*, 54);
  - **O5** (ellisse di semiassi 22,2 e 6,1, raggio di curvatura minimo 1,676,
    verso l'interno a 3,8): nessun messaggio, due spline aperte di 16 punti di
    controllo, sopra e sotto l'asse maggiore, che si toccano in (303,7023;
    220,7) e (337,0977; 220,7), dove la parallela grezza si incrocia: AutoCAD
    toglie le code. Il pezzo sotto (parametri da 3,7621 a 5,6627) è scritto
    prima di quello sopra (da 0,6205 a 2,5211);
  - **lo scarto di AutoCAD** dalla parallela esatta, misurato sui file, è circa
    1e-3 su O1 (ellisse di semiassi 25 e 10 a 3,7, 64 punti) e 5,6e-4 su O5:
    circa 2e-5 della dimensione della curva. La tolleranza scelta, 2^-16 della
    dimensione (scelta 7), dà 7,6e-4 e 6,8e-4: lo stesso ordine, con circa gli
    stessi punti di controllo (la richiesta lo chiede: la spline si disegna, si
    salva e si modifica);
  - **`FILLET`**: un'ellisse intera non si taglia (F1 di
    `autocad-curve-modifica` e di `autocad-curve-modifica-2`); arco d'ellisse
    e arco si tagliano tutti e due (F2); fra due ellissi `Unable to fillet
    curves.` (F3); spline e linea (F4: scelta la spline nel suo inizio (310;
    315), la linea in (362; 358)) tengono la spline da (361,64; 340,62) a
    (370; 318), **dall'altra parte** del punto scelto: la parte tenuta segue
    la continuità con l'arco (regola 5 di `fillet()`), non il lato del punto
    sulla spline; due spline (F2), spline e arco (F3); arco d'ellisse e linea
    dai due lati (F4: parametri da 1,5589 a 2,5227; F5: da 0,6189 a 1,2301);
    raggio 0 fra spline e linea (F6: tutte e due fino a (339,2221;
    311,9259));
  - in cinque raccordi `FILLET` AutoCAD sceglie un cerchio diverso da quello
    del contratto. In `autocad-curve-modifica`: F2, contratto
    (158,7210119293; 339,9922970861), candidato scelto da
    `tangentCircleNear()`, AutoCAD `CD`
    (158,7345156096; 333,1599089983); F4, contratto
    (358,9; 348,2976375701), AutoCAD `CE` (358,9; 339,1708235193). In
    `autocad-curve-modifica-2`: F2, contratto
    (84,3230921976; 314,0547953920), AutoCAD `FA`
    (87,0917390004; 308,6681451449); F4, contratto
    (192,6; 310,1005219717), AutoCAD `FC` (192,6; 328,6993923922); F5,
    contratto (258; 310,5174581208), AutoCAD `FD` (258; 328,2087212143).
    I riferimenti fissano il risultato del contratto e registrano il cerchio di
    AutoCAD nella provenienza. In più, F1 di `autocad-curve-modifica-2` ha lo
    stesso cerchio di AutoCAD, ma il contratto dà l’arco corto di 154,55°, da
    209,39° a 3,95°, e non tiene la spline dall’inizio; AutoCAD tiene la spline
    dall’inizio e dà l’arco lungo di 205,45°. F1 del primo file e F3 e F6 del
    secondo coincidono invece con il contratto;
  - **snap** (`autocad-spline-snap`): `_tan` e `_per` da un punto dato su SA–SE
    (aperte e chiuse, per passaggi, per vertici, razionale); con più tangenti
    possibili (SB, SD) AutoCAD prende quella vicina al punto di scelta.
- **Non verificato:** nessun prototipo, quindi i costi sono un obiettivo
  (Decisione, punto 10). Il controllo indipendente dei riferimenti mostra che
  la regola del lato locale della spline in `FILLET` (scelta 11, strada a)
  **non** dà `CE` in F4 di `autocad-curve-modifica`: dà il centro
  (358,9; 348,2976375701), la parte della spline dall'inizio e l'arco corto,
  mentre AutoCAD dà `CE`, centro (358,9; 339,1708235193), la parte opposta e
  l'arco lungo. La scelta del responsabile nella issue #431 mantiene il
  contratto; le altre quattro differenze sono elencate sopra. Non è provato
  che cosa faccia AutoCAD con la parallela di una
  spline che si incrocia da sola o con uno spigolo (*Kink*).

### I casi della richiesta

| Caso | Risposta del contratto |
|---|---|
| O1–O3 di `autocad-curve-modifica`; O1–O4 di `autocad-curve-modifica-2` | `offsetCurve`: un pezzo, spline di grado 3 non razionale, chiusa per O1 di tutti e due i file; entro la tolleranza dalla parallela esatta, con al più 1,5 volte i punti di controllo di AutoCAD (Verifica) |
| O5 di `autocad-curve-modifica-2` | due pezzi aperti, senza le code, che finiscono nei due autoincroci della parallela grezza; l'ordine è quello lungo l'ellisse (prima quello sopra), confrontato come insieme |
| un'ellisse verso l'interno oltre il semiasse minore | `vanished` |
| F1, F2, F4 di `autocad-curve-modifica`; F1–F6 di `autocad-curve-modifica-2` | `fillet` di `any_tangency.hpp`: punti di tangenza, parti tenute e arco; l'ellisse intera non ha estremi (come un cerchio); F6 con il raggio 0, all'incrocio |
| F3 di `autocad-curve-modifica` (due ellissi) | il contratto dà il raccordo; lo rifiuta Tecnigrafo, come AutoCAD (ADR 0060 di Tecnigrafo, punto 3) |
| `_tan` e `_per` di `autocad-spline-snap` | `tangentsFrom` e `perpendicularFeet`: tutti i punti in ordine lungo la spline, Tecnigrafo prende il vicino al cursore |

Le risposte con i valori le scrive il pacchetto di riferimenti (Verifica).

## Alternative considerate

- **Esito 1 o 2 (OCCT):** esclusi dall'ADR 0008, punto 4, e dall'ADR 0030 di
  Tecnigrafo, punto 5. `Geom2d_OffsetCurve` con l'approssimazione di OCCT
  darebbe la parallela, ma `core` di Tecnigrafo non lo usa.
- **Esito 4:** il bisogno spetta a solid-space (sopra).
- **La parallela come curva esatta** (un tipo «curva parallela» invece di una
  spline): Tecnigrafo dovrebbe scrivere nel DXF una spline lo stesso, e i file
  non sarebbero più confrontabili con quelli di AutoCAD.
- **Una tolleranza assoluta** (per esempio 1e-3 unità di disegno): cambierebbe
  senso con la scala del disegno (ADR 0009); quella relativa alla dimensione
  della curva no.
- **Una tolleranza più stretta** (2^-17, circa il 20% di punti in più) **o più
  larga** (2^-15, su O5 2,4 volte lo scarto di AutoCAD): scartate con la
  scelta 7.
- **Tenere le code della parallela** (la curva grezza com'è): AutoCAD le
  toglie (O5), e la curva grezza si incrocia da sola.
- **Togliere solo i cappi della parallela grezza**, invece di tutto ciò che sta
  più vicino di |d| alla curva: dà lo stesso su O5, ma non ha una definizione
  semplice; la distanza dalla curva sì, ed è la stessa regola di
  `offsetPolyline` («il risultato non incontra la curva di partenza»).
- **Decisioni esatte per i raccordi con un'ellisse:** i centri stanno su una
  curva di grado 8; scartate con la scelta 6.
- **Il cerchio del raccordo con una spline scelto solo per vicinanza ai punti
  indicati** (strada b, come `CIRCLE` tangente-tangente-raggio): non dà `CE` in
  F4 nemmeno lui (il cerchio più vicino ai punti indicati è quello del
  contratto, #431) e ignora il lato che i punti mostrano, che per linee e archi
  è la regola 3 di `fillet()`; il lato locale (strada a) la estende alla spline.
- **Tangenti e perpendicolari anche sull'ellisse:** mancano anche oggi
  (ADR 0017, punto 10), ma non sono nel piano della 0.8.2; restano fuori
  (scelta 12).

## Decisione

1. **Due intestazioni nuove in `geom2d`:** `free_offset.hpp`, con
   `kRelativeOffsetSplineTolerance`, `kMaxOffsetControlPoints`,
   `SplineOffset` e `offsetCurve` per `Ellipse` e per `Spline`;
   `any_tangency.hpp`, con `SplinePoint`, `tangentsFrom` e
   `perpendicularFeet` per la spline, `AnyTangencyPoint`, `AnyFillet` e
   `fillet` per `AnyCurve` ([ADR 0021](0021-intersezioni-e-tagli-con-ellissi-e-spline.md)).
   Nessuna intestazione accettata cambia: con due curve di `curves.hpp` il
   nuovo `fillet` è quello di `tangency.hpp`, bit per bit.
2. **La parallela** (`offsetCurve`): una distanza con segno, positiva a
   sinistra come in `offset.hpp` (dentro per un'ellisse); il risultato è un
   elenco di pezzi, ognuno una spline di grado 3, non razionale, con i nodi
   agganciati e i nodi interni liberi, nel verso della sorgente (scelta 9).
   Un pezzo è chiuso, con il primo e l'ultimo punto di controllo uguali bit per
   bit, quando la sorgente è chiusa (ellisse intera, spline chiusa) e non si
   toglie niente.
3. **Che cosa resta** (scelta 10): della parallela grezza della curva com'è
   (a uno spigolo, l'arco di raggio |d| intorno allo spigolo) si tengono i
   punti a distanza |d| dalla curva, e si toglie ciò che è più vicino: così
   cadono le code di O5. I pezzi vanno nell'ordine lungo la sorgente dal suo
   inizio; un pezzo che passa per l'inizio di una curva chiusa è uno solo e va
   per ultimo; i riferimenti confrontano i pezzi come insieme. Esiti: `done`,
   `vanished` quando non resta niente, `failed` per la distanza zero (il
   risultato sarebbe la curva stessa) e oltre il tetto dei punti di controllo.
4. **La fascia** (scelta 6): le decisioni della parallela (esito, numero dei
   pezzi, pezzi chiusi, estremi) e dei raccordi con un'ellisse o una spline
   sono fissate fuori dalla fascia δ = `kRelativeSplineBand` · N e libere
   dentro, come per la spline (ADR 0019, punto 4); per l'ellisse è
   un'eccezione al punto 1 dell'[ADR 0013](0013-esatto-dove-serve.md), decisa
   dal responsabile il 2026-12-01.
5. **La tolleranza della parallela** (scelta 7): ogni pezzo sta entro
   T = 2^-16 · S dal suo pezzo esatto, nei due versi, con S il maggiore fra
   |d| e il lato più lungo dell'ingombro della curva com'è; gli estremi dei
   pezzi stanno entro `kRelativeNearestError` · N.
6. **Il tetto** (scelta 8): al più `kMaxOffsetControlPoints` = 4096 punti di
   controllo per pezzo; oltre, `failed`. Il numero vero si controlla nella
   Verifica sui casi di AutoCAD.
7. **I raccordi** (scelta 11): fra due curve di `curves.hpp` vale `fillet()`
   di `tangency.hpp`. Con un'ellisse o una spline, le stesse regole con questi
   cambiamenti: niente regola 1; nella regola 2 le intersezioni
   dell'ADR 0021; nella regola 3 il lato di un'ellisse è dentro o fuori
   dall'ellisse intera, come per il cerchio, e quello di una spline è il lato
   locale, rispetto alla tangente nel suo punto più vicino al punto indicato
   (un punto indicato sulla spline dà `ambiguousPick`); fra i cerchi sui lati
   indicati il più vicino ai punti indicati. La parte tenuta segue la regola 5
   (continuità con l'arco): un arco d'ellisse si allunga lungo la sua ellisse,
   una spline lungo le semirette, e dà `radiusTooLarge` se dovrebbe tornare
   indietro su una semiretta. Un'ellisse intera e una spline chiusa non hanno
   estremi, come il cerchio. Il contratto raccorda anche due ellissi; le
   rifiuta Tecnigrafo.
8. **Tangenti e perpendicolari** (scelta 12): solo sulla spline com'è; tutti
   i punti in ordine lungo la spline dal suo inizio, compresi gli spigoli (con
   le due tangenti da un lato e dall'altro), gli estremi e il punto stesso
   quando sta sulla curva; fascia per i punti vicini e i contatti radenti.
9. **Determinismo:** la regola dell'ADR 0008, punto 5, senza trigonometria
   oltre quella di `robust`.
10. **Prestazioni**, obiettivo da misurare nella tappa: la parallela di
    un'ellisse o di una spline di qualche decina di punti di controllo in
    qualche millisecondo (un comando, non uno snap); `tangentsFrom` e
    `perpendicularFeet` in qualche decina di microsecondi, come `nearest`
    (ADR 0019, punto 11); un raccordo in qualche millisecondo. La misura entra
    nelle note di rilascio.
11. **Obiettivi raggiungibili adottati.** Si garantiscono le decisioni fuori
    dalla fascia, la tolleranza della parallela e gli errori dichiarati.
    **Non** si garantiscono, e restano fuori:
    - le decisioni dentro la fascia (punto 4);
    - gli stessi punti di controllo e nodi di AutoCAD: si confrontano le curve,
      non i dati (come per D3 del piano della 0.8.2 di Tecnigrafo);
    - l'ordine dei pezzi di AutoCAD (O5);
    - la parallela di una spline che si incrocia da sola uguale a quella di
      AutoCAD (non provata);
    - tangenti e perpendicolari sull'ellisse;
    - la parallela delle curve di `curves.hpp` e delle polilinee, che resta
      quella di `offset.hpp`.

## Contratto

Intestazioni pubbliche in bozza in questa pull request (ADR 0007, punto 15):

- `geom2d/include/solid_space/geom2d/free_offset.hpp`:
  - `kRelativeOffsetSplineTolerance` = 2^-16, `kMaxOffsetControlPoints` = 4096;
  - `SplineOffset`, con `OffsetOutcome` di `offset.hpp`, e le due
    `offsetCurve`, con la definizione del risultato esatto, la tolleranza, la
    forma dei pezzi e la fascia.
- `geom2d/include/solid_space/geom2d/any_tangency.hpp`:
  - `SplinePoint`, `tangentsFrom` e `perpendicularFeet`, con la fascia;
  - `AnyTangencyPoint`, `AnyFillet` e `fillet`, con i cambiamenti delle regole
    di `fillet()` di `tangency.hpp` e la fascia.

Le diagnosi sono quelle di `diagnosis.hpp`, senza codici nuovi: per le curve
quelle della loro intestazione; per la distanza `invalidValue` o
`outOfDomain` con input 1, e `outOfDomain` per un punto di controllo di un
pezzo oltre il dominio; per i raccordi quelle di `fillet()` di
`tangency.hpp`, con gli stessi numeri. Le funzioni sono solo dichiarate; il
test `tests/geom2d/any_curve_contract_test.cpp` controlla anche queste firme,
le costanti e che `offsetCurve` e `fillet` di una `Curve` restino quelle
accettate.

## Conseguenze

- Componente: `geom2d`, con due intestazioni nuove, sopra lo strumento delle
  spline dell'ADR 0019 e le intersezioni dell'ADR 0021. Nessuna dipendenza
  nuova.
- **Per Tecnigrafo** (lo decide il responsabile, con le schede di PT13, PT19
  e PT20):
  - `OFFSET` di ellissi e spline scrive una `SPLINE` per pezzo, aperta (`70`
    8) o chiusa (`70` 9), senza punti di passaggio; il lato si sceglie con il
    punto indicato, rispetto alla tangente nel punto più vicino;
  - gli esiti `vanished` e `failed` danno i messaggi dell'ADR 0060 di
    Tecnigrafo, punto 9; la distanza zero non arriva mai (AutoCAD chiede una
    distanza positiva);
  - `FILLET` con ellissi e spline passa le curve come `AnyCurve`: la parte
    tenuta di una spline con `part()`, quella di un arco d'ellisse con il
    parametro della posizione; il rifiuto fra due ellissi resta di Tecnigrafo;
  - gli snap *Tangente* e *Perpendicolare* sulla spline prendono il punto
    vicino al cursore fra quelli restituiti.
- **Rischi.** La parallela con le code (autoincroci della curva grezza) e il
  numero dei punti di controllo sono la parte nuova e delicata; i raccordi con
  una spline possono avere molti candidati. I pacchetti hanno riferimenti di
  fascia forte.
- **Pacchetti, in via indicativa** (il piano lo scrive il responsabile
  all'apertura), dopo la revisione del contratto `[0.4-C]`, lo strumento delle
  spline e le intersezioni: tangenti e perpendicolari; la parallela senza code;
  le code; i raccordi.
- Fuori da questa richiesta: punto 11.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti prima da un
  agente diverso da chi scrive il codice (ADR 0004), con dati in `double` come
  Tecnigrafo li darebbe:
  - i casi della richiesta (tabella sopra), con i valori di AutoCAD come
    verità entro la tolleranza dichiarata, salvo i raccordi F2 e F4 di
    `autocad-curve-modifica` e F1, F2, F4 e F5 di
    `autocad-curve-modifica-2`, per i
    quali vale il risultato del contratto elencato sopra
    ([ADR 0013](0013-esatto-dove-serve.md), punto 5): per la parallela la
    distanza dalla parallela esatta e quella dalla spline di AutoCAD, e un
    numero di punti di controllo al più 1,5 volte quello di AutoCAD (O1 di
    `autocad-curve-modifica`: al più 96);
  - la parallela: ellissi di rapporto 1, 0,4 e 0,01, archi d'ellisse, spline
    aperte, chiuse, razionali, di grado 1, 2 e 10, con uno spigolo; dentro e
    fuori, con distanze sotto, attorno e sopra il raggio di curvatura minimo;
    `vanished`, `failed` per la distanza zero e oltre il tetto; alle scale
    dell'ADR 0009;
  - i raccordi: ogni coppia di tipi con ellissi e spline, dai due lati, con il
    raggio 0, con la tangenza sul prolungamento (semiretta, ellisse),
    `ambiguousPick`, `radiusTooLarge`; con due curve di oggi, lo stesso
    risultato di `tangency.hpp`;
  - tangenti e perpendicolari: punti fuori, sulla curva, vicino agli spigoli,
    con più soluzioni.

  Dove il caso cade nella fascia, il riferimento scrive le proprietà che
  valgono per ogni scelta, non il risultato.
- **Valori attesi** indipendenti dal programma: la parallela esatta e le sue
  code calcolate con `mpmath` a precisione alta (punti della curva grezza,
  distanza dalla curva); i raccordi e le tangenze come radici certificate in
  `mpmath`; confronti con la tolleranza dell'errore garantito.
- **Proprietà**, provate dai test del pacchetto su dati generati in modo
  deterministico: ogni punto di un pezzo della parallela sta a |d| ± T dalla
  curva; il cerchio di un raccordo è tangente alle due curve entro l'errore e
  sta sui lati indicati; `nearest` (ADR 0019) dà uno dei piedi di
  `perpendicularFeet` o un estremo.
- **Determinismo:** il job della CI che confronta i risultati sui tre sistemi
  (ADR 0008, punto 5) include questi casi.
- **Criteri di chiusura**, dal «quando è soddisfatta» della richiesta:
  - [ ] su questi casi `offsetCurve`, `fillet`, `tangentsFrom` e
    `perpendicularFeet` danno gli stessi risultati, bit per bit, sui tre
    sistemi operativi;
  - [ ] il responsabile verifica dal lato di Tecnigrafo che `OFFSET` di
    ellissi e spline sta entro la tolleranza dichiarata, che `FILLET` dà i
    raccordi di AutoCAD dei file di prova, salvo i cinque della #431, dove dà
    un altro cerchio, e F1 di `autocad-curve-modifica-2`, dove dà un altro
    arco, e che gli snap *Tangente* e *Perpendicolare* della
    spline danno i punti di AutoCAD, con lo stesso risultato su Linux, Windows
    e macOS (PT13, PT19 e PT20).
