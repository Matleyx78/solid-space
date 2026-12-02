# ADR 0021: Intersezioni e tagli con ellissi e spline

- **Stato:** Accettato
- **Data:** 2026-12-01
- **Corretto:** 2026-12-01 — decisioni della revisione del contratto
  (#333): fascia di `intersect` simmetrica nei due ordini (#342); contatto
  agli spigoli di una spline (#343); un taglio per ogni passaggio di una
  spline per lo stesso punto (#344); soglia di fusione dei tagli per coppia
  (#345, ingresso fuori dall'uso reale); `onSameEllipse` con `<=` (#346,
  punto 8). Dove il testo sotto dice altro vale `any_curve.hpp`.
- **Richiesta:** #324 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1079
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4, per Tecnigrafo 0.8.2 (scheda da scrivere all'apertura)

## Richiesta

Nella 0.8.2 un'ellisse e una spline devono tagliare, tagliarsi e prolungarsi
in `TRIM` ed `EXTEND`, dare lo snap *Intersezione* e, per gli archi della
stessa ellisse, unirsi con `JOIN`. Oggi l'ellisse incontra le curve senza dare
posizioni sull'altra curva e non entra in `intersectAlong`; la spline non
incontra niente. La richiesta chiede le intersezioni della spline con ogni
curva, i tagli con ellissi e spline come ospite e come bordo, l'ospite
prolungato e la coincidenza di due archi della stessa ellisse. Il testo
completo è nella issue #324; blocca PT13, PT18 e PT21 della 0.8.2 di
Tecnigrafo.

## Valutazione

- **Spetta a solid-space.** Dove due curve si incontrano, in che ordine lungo
  l'ospite e se due archi stanno sulla stessa ellisse sono decisioni del
  piano, compito di `geom2d` ([ADR 0008](0008-componente-geom2d.md)). L'ADR
  0060 di Tecnigrafo, punto 9, le chiede qui, e la facciata di `core` le
  traduce soltanto.
- **Esiti 1 e 2 esclusi da un vincolo già preso:** `geom2d` compila senza
  OCCT ([ADR 0008](0008-componente-geom2d.md), punto 4; ADR 0030 di
  Tecnigrafo, punto 5; [ADR 0007](0007-tappe-su-richiesta.md), punto 8).
- **Esito 3**, in `geom2d`, con un'intestazione nuova. Nessuna dipendenza
  nuova.
- **Che cosa è esatto.** Due curve di `curves.hpp` restano come oggi
  ([ADR 0010](0010-posizione-e-intersezioni-nel-piano.md)); un'ellisse con
  una curva o con un'altra ellisse resta esatta, con lo strumento di quarto
  grado della 0.3 ([ADR 0017](0017-ellisse-nel-piano.md), punto 4): la nuova
  funzione aggiunge solo il parametro. Con una spline vale la **fascia**
  dell'[ADR 0019](0019-spline-nel-piano.md), punto 4 (decisione del
  responsabile del 2026-12-01): una spline incontra una retta nelle radici di
  un polinomio di grado fino a 10 per arco di nodi, un'ellisse in quelle di uno
  di grado fino a 20, un'altra spline in quelle di uno di grado fino a 100.
- **Che cosa lo rende possibile.** Lo strumento delle spline dell'ADR 0019
  (archi di Bézier razionali, inviluppo convesso, valutazioni con errore
  garantito, radici certificate nella base di Bernstein): due curve si
  scartano dove gli inviluppi non si toccano, si suddividono dove si toccano,
  e un punto comune si certifica con il passo di Newton sugli intervalli
  (Krawczyk) dove l'incrocio è netto. Dove le curve restano entro la fascia
  per un tratto (una tangenza, un incrocio quasi radente, un tratto in
  comune) la suddivisione si ferma e l'esito è libero.
- **Le posizioni portano un parametro.** `TRIM` ed `EXTEND` scrivono il
  parametro nuovo di un arco d'ellisse (T3: da 1,159 a 5,124; X3: il finale
  passa a 331,6°) e tagliano una spline con `part()` dell'ADR 0019, che prende
  una `SplinePosition`. Per questo la posizione di ogni punto dà la stazione
  sulle curve di oggi, il parametro sull'ellisse e quello sulla spline (anche
  su una semiretta del prolungamento, per `EXTEND`). La lunghezza d'arco
  dell'ellisse non serve: il parametro si ricava esattamente dal punto con
  l'inversa della mappa F.
- **Su che cosa si basa:** il testo della richiesta; gli ADR 0059 e 0060 e
  il piano della 0.8.2 di Tecnigrafo (da `main`, `34e8a1d`); la guida
  `docs/tappe/0.8.2/dxf-di-prova.md` di Tecnigrafo e le descrizioni delle
  pull request 5–13 e 26–30 di `Matleyx78/dxf-test-file`; per il metodo,
  T. W. Sederberg e T. Nishita, *Curve intersection using Bézier clipping*
  (1990), citato come documentazione e non come codice. Dai file:
  - `TRIM` di un'ellisse lascia un `ELLIPSE` (T3 di `autocad-curve-modifica`;
    T2 e T3 di `autocad-curve-modifica-2`); un'ellisse intera fra due linee
    perde solo la calotta dal lato scelto, e resta un arco solo (T4: 4,2272 →
    8,3391, con il finale oltre 2π; T5: 1,0305 → 5,2527);
  - `EXTEND` di un arco d'ellisse lo porta lungo la sua ellisse (X3 di
    `autocad-curve-modifica`; X1 di `autocad-curve-modifica-2`, fino a 5,7125);
    quello di una spline aggiunge il tratto dritto lungo la tangente dai due
    estremi, con nodi negativi all'inizio (X4; X2 e X3), come dice l'ADR
    0019, punto 3;
  - lo snap *Intersezione* sulle spline (`autocad-spline-snap`, SX, SR, SB2 e
    SD2 con linea, arco, cerchio, ellisse, polilinea e spline) prende il punto
    vicino al cursore fra quelli della coppia: le intersezioni servono tutte;
  - `JOIN` di due archi della stessa ellisse che la chiudono dà un'ellisse
    intera senza domande, con un vuoto un arco solo (J1 e J2 di
    `autocad-curve-modifica-2`), e un arco d'ellisse come sorgente prende solo
    archi d'ellisse (J3). La regola che li riconosce è quella delle tolleranze
    dell'[ADR 0009](0009-regola-delle-tolleranze-del-piano.md), come per gli
    archi dello stesso cerchio.
- **Non verificato:** nessun prototipo, quindi le prestazioni sono un
  obiettivo da misurare (Decisione, punto 10). I punti di AutoCAD
  dell'intersezione sono il riferimento entro la loro precisione (le linee di
  `autocad-spline-snap` tornano entro 4,9e-4 con la sonda di AutoCAD): non si
  è calcolato qui nessun caso.

### I casi della richiesta

| Caso | Risposta del contratto |
|---|---|
| T1–T4 di `autocad-curve-modifica`; T1–T3 di `autocad-curve-modifica-2` | `intersectAlong` con l'ospite com'è: i tagli in ordine lungo l'ospite, con il parametro dell'ellisse (il nuovo parametro del DXF) o della spline (per `part()`) |
| T4 e T5 di `autocad-curve-modifica-2` (ellisse intera fra due linee) | quattro tagli lungo l'ellisse dal suo inizio; Tecnigrafo toglie il tratto fra i due tagli che contiene il clic, e resta un arco solo |
| X1–X4 di `autocad-curve-modifica`; X1–X3 di `autocad-curve-modifica-2` | l'ospite prolungato: l'arco d'ellisse con la sua ellisse (tagli `afterEnd`), la spline con le semirette (tagli `beforeStart` o `afterEnd` con il parametro per `part()`) |
| `_int` di `autocad-spline-snap` | `intersect` della spline con ogni curva: tutti i punti in ordine, Tecnigrafo prende il vicino al cursore |
| J1–J3 di `autocad-curve-modifica-2` | `onSameEllipse` vero per gli archi della stessa ellisse; la linea di J3 non è un'ellisse |
| una spline tangente a una linea | nella fascia: nessun punto, uno `touching` o due vicinissimi |
| due spline con un tratto in comune | un `AnyOverlap` con gli estremi vicino a quelli del tratto |
| una spline che passa per il vertice di una polilinea | due pezzi danno due punti entro la fascia: in `intersectAlong` uno o due tagli vicinissimi (fascia), che Tecnigrafo tratta con la regola delle tolleranze |
| un'ellisse e una spline quasi tangenti | nella fascia, come la tangenza; fuori dalla fascia due incroci |

Le risposte con i valori le scrive il pacchetto di riferimenti (Verifica).

## Alternative considerate

- **Esito 1 o 2 (OCCT):** esclusi dall'ADR 0008, punto 4, e dall'ADR 0030 di
  Tecnigrafo, punto 5. `Geom2dAPI_InterCurveCurve` di OCCT farebbe le
  intersezioni, ma `core` di Tecnigrafo non lo usa.
- **Esito 4:** il bisogno spetta a solid-space (sopra).
- **Ellisse e spline dentro `Curve`:** ogni funzione accettata che prende
  `Curve` (`side`, `length`, la parallela, le tangenze, i raccordi, i
  contorni dei retini) dovrebbe dire che cosa fa con loro, e la facciata di
  Tecnigrafo troverebbe due alternative nuove dove non se le aspetta. Una
  variante nuova, con le funzioni che servono, non cambia niente di accettato
  (già deciso: commento nella #324 e scelta 1 del 2026-12-01).
- **Nomi nuovi invece dei sovraccarichi** (`intersectAny`): più espliciti, ma
  la facciata sceglierebbe il nome a seconda del tipo. Con lo stesso nome una
  `Curve` e un'`Ellipse` chiamano ancora le funzioni di oggi, perché una
  `Curve` non si converte in `AnyCurve` (scelta 2).
- **Posizioni sull'ellisse come lunghezza d'arco:** chiederebbe un integrale
  ellittico per ogni punto (ADR 0017, Alternative), e `TRIM` scrive il
  parametro, non la lunghezza.
- **Decisioni esatte anche con la spline:** scartate dal responsabile il
  2026-12-01 (ADR 0019, Alternative).
- **Approssimare la spline con segmenti o archi e usare `intersectAlong`
  com'è:** il numero dei punti e le tangenze diventerebbero scelte
  dell'approssimazione; la fascia dichiarata le rende invece un errore
  garantito e piccolo.
- **La coincidenza delle ellissi con la distanza di Hausdorff fra le due
  ellissi:** più generale, ma non si confronta in modo esatto con epsilon; la
  regola scelta confronta centri e semiassi, con il caso dei quasi cerchi a
  parte (Decisione, punto 8).
- **Una libreria esistente:** le stesse ragioni dell'ADR 0019 (dipendenza
  nuova, virgola mobile senza le garanzie dell'ADR 0008, punto 5, nessun
  contratto nostro).

## Decisione

1. **Un'intestazione nuova in `geom2d`, `any_curve.hpp`**, con la variante
   `AnyCurve`, la posizione `AnyPosition`, `toAnyCurve`, i tipi dei
   risultati e le funzioni `intersect`, `intersectAlong` e `onSameEllipse`.
   `Curve` non cambia e nessuna intestazione accettata cambia.
2. **`AnyCurve`** = `Segment`, `Arc`, `Circle`, `PolylineSegment`,
   `Ellipse`, `Spline`, ognuna con il suo significato e il suo prolungamento
   (l'ellisse intera, le semirette della spline). Una `Curve` diventa
   `AnyCurve` con `toAnyCurve`.
3. **`intersect` e `intersectAlong` sovraccaricati su `AnyCurve`**, per
   l'ospite e per i bordi. Con due curve di `curves.hpp` danno il risultato di
   `intersection.hpp` bit per bit, con la stazione come parametro; con
   un'ellisse e una curva o un'altra ellisse quello di `ellipse.hpp`, con il
   parametro in più.
4. **`AnyPosition`**: una `Location` e un parametro (scelta 3): la stazione
   per le curve di `curves.hpp`; per l'ellisse il parametro in [0,
   `kFullTurn`), quello che `TRIM` ed `EXTEND` scrivono (il giro oltre 2π, come
   in T4, lo aggiunge Tecnigrafo); per la spline il parametro u, anche sulle
   semirette. Per ellisse e spline il parametro non è una decisione: il punto
   a quel parametro sta entro `kRelativeNearestError` · N dal punto esatto.
5. **La fascia con una spline** (ADR 0019, punto 4): fuori dalla fascia
   δ = `kRelativeSplineBand` · N il risultato è quello esatto; dentro, un
   incrocio netto è un punto `crossing` e un tratto in comune è un
   `AnyOverlap`, e ogni altro caso (tangenze, quasi tangenze, punti vicini) è
   libero. I punti stanno entro `kRelativeNearestError` · N da un punto di
   ciascuna curva. `sameCurve` non si usa con una spline, che non ha una
   curva di supporto: una tangenza è `touching` (scelta 4). I tratti in comune
   si cercano con ogni tipo di curva (una spline razionale di grado 2 può
   essere esattamente un arco, come quelle che nascono da `JOIN`).
6. **I tagli** (`intersectAlong`): un solo ordine lungo l'ospite; i punti di
   bordi diversi che sono lo stesso punto esatto si uniscono senza spline come
   oggi; con una spline due punti entro 2δ possono restare due tagli o
   diventarne uno (fascia), e Tecnigrafo tratta un pezzo degenere con la regola
   delle tolleranze, come oggi (ADR 0036 di Tecnigrafo, punto 5).
7. **Il prolungamento:** l'arco d'ellisse prolungato è la sua ellisse,
   l'ellisse intera è prolungamento di sé stessa; la spline aperta ha le due
   semirette (ADR 0019, punto 3), e un taglio su una semiretta dà la
   posizione che `part()` prende. Un tratto in comune che correrebbe
   all'infinito su una semiretta si ferma dove i suoi punti escono dal dominio
   (`kMaxCoordinate`); i punti isolati oltre il dominio si contano in
   `omittedBeyondDomain`, come oggi.
8. **`onSameEllipse`** (scelta 5): due ellissi stanno sulla stessa ellisse,
   con epsilon della regola, quando i centri stanno entro epsilon e i
   semiassi a e b dell'una stanno entro epsilon di +(a, b) o di −(a, b)
   dell'altra (lo stesso segno per tutti e due), oppure tutte e due stanno
   entro epsilon da un cerchio (|a| − |b| ≤ epsilon, uguaglianza compresa) e i
   raggi differiscono al più di epsilon. Ogni
   confronto è esatto; contano le ellissi che portano gli archi, non i
   parametri. I parametri dell'altro arco sull'ellisse della sorgente li
   ricava Tecnigrafo dai suoi estremi, come per gli archi.
9. **Determinismo:** la regola dell'ADR 0008, punto 5; nessuna trigonometria
   oltre `robust::atan2` per il parametro di un punto dell'ellisse.
10. **Prestazioni**, obiettivo da misurare nella tappa con il banco di prova:
    un `TRIM` con una decina di bordi curvi su un'ospite spline sotto il
    millisecondo; una coppia spline–curva non degenere in qualche decina di
    microsecondi, così lo snap su un disegno con un centinaio di curve, dopo il
    filtro dell'ingombro, non si sente. La correzione delle prestazioni della
    #304 è il punto di partenza. La misura entra nelle note di rilascio.
11. **Obiettivi raggiungibili adottati.** Si garantiscono le decisioni esatte
    dove lo erano, le decisioni fuori dalla fascia con una spline e gli errori
    dichiarati. **Non** si garantiscono, e restano fuori:
    - le decisioni dentro la fascia (punto 5), comprese quelle che uniscono i
      tagli vicini (punto 6);
    - gli autoincroci di una sola spline (nessun comando li chiede);
    - `magnitude` ed `endpoints` per `AnyCurve`: ci sono già per ogni tipo, e
      un sovraccarico su `AnyCurve` renderebbe ambigua una chiamata con un
      `Arc` (come `endpoints(arc)` di Tecnigrafo);
    - i retini con lati curvi (#329), passati alla 0.8.5 di Tecnigrafo
      (decisione del 2026-12-01).

## Contratto

Intestazione pubblica in bozza in questa pull request (ADR 0007, punto 15):

- `geom2d/include/solid_space/geom2d/any_curve.hpp`:
  - `AnyCurve`, `toAnyCurve`, `AnyPosition`;
  - `AnyIntersectionPoint`, `AnyOverlapEnd`, `AnyOverlap`, `AnyIntersections`
    e `intersect`, con le risposte di `intersection.hpp` ed `ellipse.hpp` dove
    valgono, la fascia con una spline e gli errori dei punti e dei parametri;
  - `AnyCutterContact`, `AnyCut`, `AnyCutterOverlap`, `AnyHostIntersections`
    e `intersectAlong`, con `SkippedCutter` di `intersection.hpp`;
  - `onSameEllipse`, con la regola delle tolleranze.

Le diagnosi sono quelle di `diagnosis.hpp`, senza codici nuovi: per ogni
curva quelle della sua intestazione, con input 0 e 1 (per `intersectAlong` i
bordi cattivi vanno in `skipped`, con input i + 1). Le funzioni sono solo
dichiarate; il test `tests/geom2d/any_curve_contract_test.cpp`, nel bersaglio
dei test del contratto, controlla le firme, le costanti, che `Curve` non
cambi e che una `Curve` e un'`Ellipse` chiamino ancora le funzioni accettate.

## Conseguenze

- Componente: `geom2d`, con un'intestazione nuova; usa lo strumento delle
  spline dell'ADR 0019 e quello di quarto grado della 0.3. Nessuna dipendenza
  nuova.
- **Per Tecnigrafo** (lo decide il responsabile, con le schede di PT13, PT18
  e PT21):
  - la facciata passa ellissi e spline come `AnyCurve` (le curve di oggi con
    `toAnyCurve`), e due curve di oggi con le funzioni di sempre;
  - `TRIM` ed `EXTEND` prendono i tagli con `intersectAlong`: il nuovo
    parametro di un arco d'ellisse dal parametro della posizione, il pezzo di
    una spline con `part()` dalla `SplinePosition` (parametro e posizione);
  - lo snap *Intersezione* sulla spline prende il punto vicino al cursore fra
    quelli di `intersect`;
  - `JOIN` degli archi d'ellisse con `onSameEllipse` e la regola degli archi
    dello stesso cerchio di `REGOLE-NUMERICHE.md`, sezione 4, «`JOIN`», punto
    3;
  - due argomenti scritti direttamente come alternative di `Curve` (un
    `Segment` e un `Arc`) renderebbero ambigua la chiamata: si passano come
    `Curve` o come `AnyCurve`.
- **Rischi.** Le intersezioni fra spline sono il punto delicato della tappa
  (piano della 0.8.2): radici vicine, tratti in comune, incroci quasi radenti
  e le prestazioni. Il pacchetto ha riferimenti di fascia forte.
- **Pacchetti, in via indicativa** (il piano lo scrive il responsabile
  all'apertura), dopo la revisione del contratto `[0.4-C]` e lo strumento
  delle spline dell'ADR 0019: spline con le curve di oggi e con l'ellisse;
  spline con spline e tratti in comune; `intersectAlong` con tutti i tipi e il
  parametro dell'ellisse; `onSameEllipse`.
- Fuori da questa richiesta: punto 11.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti prima da un
  agente diverso da chi scrive il codice (ADR 0004), con dati in `double` come
  Tecnigrafo li darebbe:
  - i casi della richiesta (tabella sopra), con i valori di AutoCAD come
    verità confrontati con una tolleranza dichiarata
    ([ADR 0013](0013-esatto-dove-serve.md), punto 5);
  - spline con linee, archi, cerchi, polilinee, ellissi e spline: incroci
    netti, incroci quasi radenti, tangenze, tratti in comune, punti agli
    estremi e su un vertice di polilinea, alle scale dell'ADR 0009; dove il
    caso cade nella fascia, il riferimento scrive le proprietà che valgono
    per ogni scelta (i punti stanno vicino a tutte e due le curve, l'ordine,
    il numero massimo), non il risultato;
  - il prolungamento: archi d'ellisse con tagli `afterEnd`, spline con tagli
    sulle semirette, tratti in comune su una semiretta;
  - `intersectAlong` con bordi di tutti i tipi e un bordo non valido
    (`skipped`); con due curve di oggi, lo stesso risultato di
    `intersection.hpp`;
  - `onSameEllipse`: la stessa ellisse con l'asse invertito, i quasi cerchi
    con gli assi diversi, centri e semiassi a epsilon e appena oltre.
- **Valori attesi** indipendenti dal programma: le decisioni esatte con
  aritmetica esatta (come per l'ADR 0017); per la spline, punti e parametri
  calcolati con `mpmath` a precisione alta e confrontati con la tolleranza
  dell'errore garantito.
- **Proprietà**, provate dai test del pacchetto su dati generati in modo
  deterministico: lo scambio degli ingressi dà gli stessi punti fuori dalla
  fascia; ogni bordo da solo in `intersectAlong` dà i punti di `intersect`; i
  punti restituiti stanno entro l'errore da tutte e due le curve.
- **Determinismo:** il job della CI che confronta i risultati sui tre sistemi
  (ADR 0008, punto 5) include questi casi.
- **Criteri di chiusura**, dal «quando è soddisfatta» della richiesta:
  - [ ] su questi casi `intersect`, `intersectAlong` e `onSameEllipse` danno
    gli stessi risultati, bit per bit, sui tre sistemi operativi;
  - [ ] il responsabile verifica dal lato di Tecnigrafo che `TRIM` ed
    `EXTEND` con ellissi e spline danno i risultati di AutoCAD dei file di
    prova e che lo snap *Intersezione* trova i punti della spline, con lo
    stesso risultato su Linux, Windows e macOS (PT13 e PT18).
