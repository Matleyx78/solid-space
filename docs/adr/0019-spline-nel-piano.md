# ADR 0019: La spline del DXF come curva del piano

- **Stato:** Accettato
- **Data:** 2026-12-01
- **Corretto:** 2026-12-01 — decisioni della revisione del contratto
  (#333): nodi di bordo ripetuti più di grado + 1 volte ammessi, curva
  degenere decisa sui punti di controllo usati (#335); estremo stazionario
  (#336); parametri che i `double` non sanno tenere (#337) e nodi di `part`
  oltre il dominio (#338), ingressi fuori dall'uso reale; nodi esterni di
  `elevateDegree` (#339); una sola posizione per la cucitura di una chiusa
  (#354). 2026-12-04 — pesi di `part` attraverso la cucitura di una chiusa
  razionale oltre il rapporto di dominio (#444). 2026-12-06 — pesi e punti
  di controllo di `elevateDegree` fuori dal dominio (#464). Dove il testo
  sotto dice altro vale `spline.hpp`.
- **Richiesta:** #325 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1079
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4, per Tecnigrafo 0.8.2 (scheda da scrivere all'apertura)

## Richiesta

Dalla 0.8.2 Tecnigrafo legge, disegna e riscrive la `SPLINE` di AutoCAD nel
piano: grado da 1 a 10, nodi, pesi, punti di controllo, chiusa e periodica
(ADR 0059 di Tecnigrafo). La disegna da sé, ma non sa decidere niente su di
essa. Chiede il significato della spline com'è nel DXF, che cosa si rifiuta,
gli estremi, il punto a un parametro, l'ingombro, il punto più vicino,
l'attraversamento e la finestra, la spline divisa e fra due posizioni,
l'inserimento di un nodo e l'elevazione del grado. Il testo completo è nella
issue #325; blocca PT12, PT13, PT15, PT17 e PT23 della 0.8.2 di Tecnigrafo.

## Valutazione

- **Spetta a solid-space.** Il punto più vicino, l'attraversamento, i pezzi di
  una spline e il nodo inserito sono decisioni e costruzioni geometriche del
  piano, compito di `geom2d` ([ADR 0008](0008-componente-geom2d.md)). L'ADR 0059
  di Tecnigrafo, punti 3 e 6, le affida qui e tiene per sé l'entità, il DXF, il
  disegno con de Boor entro la tolleranza in pixel, i dati di passaggio e i
  passi semplici sui dati (togliere i punti di passaggio, cambiare un peso,
  spostare un punto di controllo, invertire l'ordine).
- **Esiti 1 e 2 esclusi da un vincolo già preso:** `geom2d` compila senza OCCT
  ([ADR 0008](0008-componente-geom2d.md), punto 4; ADR 0030 di Tecnigrafo,
  punto 5; [ADR 0007](0007-tappe-su-richiesta.md), punto 8).
- **Esito 3**, in `geom2d`, con un'intestazione nuova. Nessun componente nuovo e
  nessuna dipendenza nuova; uno strumento interno nuovo per le spline (sotto).
- **L'esattezza: la fascia della spline.** Per le curve di `curves.hpp` e per
  l'ellisse le decisioni sono esatte ([ADR 0013](0013-esatto-dove-serve.md),
  punto 1). Per la spline non è praticabile: su ogni arco fra due nodi la
  curva è razionale di grado fino a 10 nel parametro, quindi una spline incontra
  una retta nelle radici di un polinomio di grado 10, un cerchio o un'ellisse in
  quelle di uno di grado 20, un'altra spline in quelle di uno di grado fino a
  100, con coefficienti razionali enormi (la divisione per le differenze dei
  nodi non è diadica). Lo strumento esatto della tappa 0.3
  (`exact/polynomial`) si ferma al quarto grado. Il responsabile ha deciso il
  2026-12-01 (commento nella #324): ogni decisione che coinvolge una spline è
  fissata dal contratto fuori da una **fascia** di larghezza dichiarata e
  libera, ma deterministica, dentro di essa; linee, archi, cerchi ed ellissi
  restano esatti. È un'eccezione al punto 1 dell'ADR 0013, che vale per la sola
  spline (Decisione, punto 4).
- **Che cosa lo rende possibile.** Ogni arco fra due nodi distinti è una curva
  di Bézier razionale, che si ricava con l'inserimento dei nodi (algoritmo di
  Boehm) e si valuta con de Casteljau in coordinate omogenee: combinazioni
  convesse, quindi stabili. La curva sta nell'inviluppo convesso dei suoi punti
  di controllo (i pesi sono positivi), e la suddivisione stringe l'inviluppo.
  Con l'aritmetica degli intervalli di `exact/interval` (o una doppia
  precisione compensata) le valutazioni hanno un errore garantito molto sotto
  la fascia, e le radici di un polinomio nella base di Bernstein (piedi delle
  perpendicolari, estremi dell'ingombro, lati di un rettangolo) si isolano per
  suddivisione e si certificano con il passo di Newton sugli intervalli
  (Krawczyk). Dove due radici sono più vicine della fascia, l'esito è libero.
- **Su che cosa si basa:** il testo della richiesta; l'ADR 0059 e il piano della
  0.8.2 di Tecnigrafo (da `main`, `34e8a1d`); la definizione delle NURBS
  (L. Piegl, W. Tiller, *The NURBS Book*, 2ª ed., capitoli 2–5: basi,
  inserimento di un nodo, elevazione del grado), citata come documentazione e
  non come codice; i DXF di prova di AutoCAD in `Matleyx78/dxf-test-file`
  (pull request 5–13 e 26–30, guida `docs/tappe/0.8.2/dxf-di-prova.md` di
  Tecnigrafo). **Prove eseguite** su quei file, con uno script di prova fuori
  dal repository:
  - *Elevate order* è l'elevazione del grado classica: ogni nodo distinto del
    dominio si ripete tante volte in più quanto sale il grado. I numeri dei
    punti di controllo e dei nodi tornano tutti: V3 di `autocad-splinedit` (5 →
    9 punti, grado 5), V5 e V10 di `autocad-spline-vertici` (6 → 12, 7 → 35).
  - `EXTEND` prolunga una spline con un **tratto dritto lungo la tangente**: un
    arco di Bézier con i punti di controllo equidistanti sulla semiretta, il
    nodo finale ripetuto `grado` volte e il parametro che continua con la
    velocità della curva, così la derivata prima è continua. X4 di
    `autocad-curve-modifica` (rifatta la spline di partenza dai punti di
    passaggio: la parte vecchia coincide entro 2e-13, i tre punti nuovi stanno
    sulla tangente, il salto del parametro è 3 · 5,6667 / 0,978 = 17,38), X2 e
    X3 di `autocad-curve-modifica-2` dai due estremi (nodi negativi all'inizio,
    punti allineati entro 1e-12).
  - `BREAK` su una spline chiusa (B11 di `autocad-break-lengthen`): il pezzo che
    passa dal punto iniziale ha i nodi che proseguono oltre la fine spostati di
    un periodo (da 65,7572 a 132,4125 = 106,2541 + 26,1584, con 106,2541 la
    fine della spline chiusa) e un nodo triplo nel punto iniziale.
- **Non verificato:** nessun prototipo degli algoritmi, quindi le prestazioni
  sono un obiettivo da misurare (Decisione, punto 11). Che *Add control point*
  di AutoCAD inserisca un nodo al parametro del punto più vicino a quello
  indicato: V1 di `autocad-splinedit` lo fa pensare (un punto di controllo in
  più, la curva uguale), lo confermano i riferimenti. Il prolungamento di una
  spline razionale e di una con i nodi non agganciati: nei file ci sono solo
  spline non razionali e agganciate; il contratto applica la stessa regola.

### I casi della richiesta

| Caso | Risposta del contratto |
|---|---|
| V2–V10, VC, VE di `autocad-spline-vertici` | spline valide; VC e VE chiuse (`isClosed`: primo e ultimo punto di controllo uguali, nodi agganciati), VE non periodica ma chiusa lo stesso: i segnali non contano |
| R1–R4 di `autocad-spline-razionali` | valide: rapporto dei pesi 6 al più (R1: 2,7 e 0,45), sotto `kMaxSplineWeightRatio` |
| G1, G2 di `autocad-spline-a-mano` | grado 1: la spezzata dei punti di controllo, G2 chiusa |
| V1 e V3 di `autocad-splinedit` | `insertKnot` al parametro del punto indicato; `elevateDegree` a 5: gli stessi dati di AutoCAD, entro l'errore |
| `BREAK` a y 500 di `autocad-curve-modifica`; B11 | i due pezzi con `part`, dalle posizioni di `nearest` dei punti indicati; B11 con i nodi oltre la fine |
| T4 di `autocad-curve-modifica` | il pezzo tenuto con `part` (le posizioni dei tagli vengono dalla #324) |
| spline di ezdxf con i nodi non agganciati | valida, gli estremi non sono punti di controllo: `endpoints` li calcola |
| finestra con i punti di controllo fuori e la curva dentro | `withinRectangle` vero, `meetsRectangle` vero |
| nodo interno ripetuto `grado` + 1 volte fra due punti di controllo uguali (F9, *Kink*, di `autocad-splinedit`) | valida: la curva resta intera, con uno spigolo |
| nodo interno ripetuto `grado` + 1 volte fra due punti di controllo diversi, o più di `grado` + 1 volte | `invalidValue`: la curva si spezzerebbe in due |
| pesi 1e-7 e 1 | `outOfDomain`: rapporto oltre 2^20 |

Le risposte con i valori le scrive il pacchetto di riferimenti (Verifica).

## Alternative considerate

- **Esito 1 o 2 (OCCT):** esclusi dall'ADR 0008, punto 4, e dall'ADR 0030 di
  Tecnigrafo, punto 5. `Geom2d_BSplineCurve` di OCCT avrebbe valutazione,
  inserimento di nodi ed elevazione, ma `core` di Tecnigrafo non lo usa.
- **Esito 4:** il bisogno spetta a solid-space (sopra).
- **Decisioni esatte anche sulla spline**, come per l'ellisse: polinomi di
  grado fino a 20 con la spline e una curva di `curves.hpp` o un'ellisse, fino
  a 100 fra due spline, con coefficienti razionali; lo strumento della 0.3
  andrebbe esteso ben oltre il quarto grado, e i casi di spline quasi tangenti
  o con un tratto in comune (frequenti: raccordi, unioni) passerebbero tutti
  dal calcolo esatto. Scartato dal responsabile il 2026-12-01.
- **Esatte tutte tranne spline-spline:** stesso costo per le prime, e lungo la
  stessa spline si mescolerebbero posizioni esatte e posizioni nella fascia,
  con un ordine che non sarebbe esatto comunque. Scartato con la precedente.
- **La spline dentro `Curve`:** come per l'ellisse (ADR 0017), ogni funzione
  accettata che prende `Curve` dovrebbe dire che cosa fa con una spline, e la
  facciata di Tecnigrafo ne troverebbe un'alternativa in più. Le funzioni che
  prendono insieme curve, ellissi e spline (intersezioni, tagli, raccordi)
  hanno una variante nuova, nella valutazione della #324.
- **La spline approssimata con archi o segmenti:** il punto più vicino, gli
  estremi di un pezzo e l'attraversamento diventerebbero scelte
  dell'approssimazione, e la curva non sarebbe più quella del file. Il
  disegno lo fa già Tecnigrafo, con la sua tolleranza in pixel.
- **Una libreria esistente:** tinyspline (MIT) e OpenNURBS (licenza propria,
  permissiva) hanno valutazione, nodi e grado, ma sarebbero una dipendenza
  nuova, con la trigonometria e la virgola mobile senza garanzie
  dell'[ADR 0008](0008-componente-geom2d.md), punto 5, e senza il nostro
  contratto; copiarne il codice chiederebbe una richiesta esplicita.
- **Riparametrizzare la spline** (nodi da 0 a 1, o sulla lunghezza d'arco):
  la richiesta lo esclude, e i nodi di AutoCAD devono restare quelli del file.

## Decisione

1. **Un'intestazione nuova in `geom2d`, `spline.hpp`**, con il tipo `Spline`,
   la posizione `SplinePosition`, il rettangolo `AxisBox` e le funzioni
   `magnitude`, `isClosed`, `endpoints`, `pointAt`, `bounds`,
   `meetsRectangle`, `withinRectangle`, `nearest`, `part`, `insertKnot` ed
   `elevateDegree`. La spline non entra in `Curve`: nessuna intestazione
   accettata cambia.
2. **`Spline` è la `SPLINE` del DXF nel piano:** grado, nodi, punti di
   controllo, pesi (vuoti se non razionale). Il significato esatto è la NURBS
   sull'intervallo utile `[u_p, u_n]`, calcolata dai `double` senza arrotondare.
   I segnali del gruppo 70 e i dati di passaggio non cambiano la curva (ADR 0059
   di Tecnigrafo, punto 1) e non entrano nel tipo. La spline è **chiusa**
   quando l'inizio e la fine esatti coincidono: lo decide `isClosed`, in modo
   esatto.
3. **Il prolungamento** di una spline aperta sono le due semirette lungo le
   tangenti agli estremi, come `EXTEND` di AutoCAD (Valutazione, prove
   eseguite); sulle semirette il parametro continua con la velocità della curva
   all'estremo. Una spline chiusa è il prolungamento di sé stessa, come un
   cerchio.
4. **La fascia della spline** (decisione del responsabile del 2026-12-01,
   eccezione al punto 1 dell'ADR 0013 per la sola spline): ogni decisione che
   coinvolge una spline (attraversamento, finestra, posizione rispetto a un
   estremo, quale candidato è il più vicino; nelle valutazioni che seguono,
   numero dei punti comuni, contatto, tratti in comune, ordine) è fissata dal
   contratto fuori da una fascia di larghezza δ = `kRelativeSplineBand` · N, con
   N la grandezza degli ingressi, ed è libera dentro di essa, deterministica ma
   non fissata, come la fascia del punto 4 dell'ADR 0013; nessun caso del
   corpus la impone. `kRelativeSplineBand` = 2^-44, quattro volte sotto la
   tolleranza relativa della regola (ADR 0009) e uguale a
   `kRelativeNearestError` dell'ellisse. Restano esatti il controllo dei dati e
   `isClosed`. Ogni funzione scrive la sua fascia nel commento.
5. **Controllo dei dati** nell'ordine di `curves.hpp`: `invalidValue` per un
   grado fuori da 1–10, troppi pochi punti di controllo, un numero di nodi o di
   pesi sbagliato, valori non finiti, nodi decrescenti, intervallo utile vuoto,
   un nodo interno ripetuto più di `grado` + 1 volte, o `grado` + 1 volte fra
   due punti di controllo diversi (la curva si spezzerebbe; `grado` + 1 volte
   fra due punti uguali è lo spigolo che scrive *Kink*, F9 di
   `autocad-splinedit`), un peso non positivo; `outOfDomain` per coordinate o nodi oltre `kMaxCoordinate` e per
   un rapporto fra il peso più grande e il più piccolo oltre
   `kMaxSplineWeightRatio` = 2^20; `degenerateCurve` quando tutti i punti di
   controllo coincidono (la curva è un punto). Nessun codice di diagnosi nuovo.
6. **Le costruzioni:** estremi entro `kRelativePointError`, uguali bit per bit
   al primo e all'ultimo punto di controllo quando i nodi sono agganciati; il
   punto a un parametro, anche sulle semirette, entro lo stesso errore;
   l'ingombro della curva (non dei punti di controllo), arrotondato verso
   l'esterno entro `kRelativePointError` · M.
7. **I pezzi** (`part`): il tratto fra due posizioni, come spline agganciata,
   con i nodi presi dalla spline, il grado della spline e i pesi solo se li ha.
   Una posizione su una semiretta aggiunge il tratto dritto di AutoCAD (punto
   3); su una spline chiusa il tratto che passa dall'inizio ha i nodi oltre la
   fine e un nodo ripetuto `grado` volte nel punto iniziale, come B11; se i
   pesi dei due tratti agganciati, scalati per condividere un solo peso nel
   punto iniziale, superano `kMaxSplineWeightRatio`, `part` dà `outOfDomain`
   sulla seconda posizione (#444). Gli
   estremi del pezzo sono i punti di `pointAt`, bit per bit; il resto sta entro
   `kRelativePointError` · N della curva esatta allo stesso parametro.
8. **Nodo ed elevazione:** `insertKnot` inserisce un nodo una volta, senza
   cambiare la curva (entro `kRelativePointError` · M); `elevateDegree` alza il
   grado come *Elevate order* di AutoCAD, con lo stesso numero di punti di
   controllo e di nodi. Le sue diagnosi si decidono sui coefficienti omogenei
   esatti dell'elevazione classica, senza fattore comune: per i punti di
   controllo usati, i coefficienti del numeratore e del denominatore sulle
   funzioni di base del grado nuovo; quelli non usati di un estremo con il nodo
   ripetuto più di grado + 1 volte (#335) restano quelli della spline, e i
   loro pesi contano nelle diagnosi. I campi della spline restituita non sono
   questi valori esatti: sono costruzioni arrotondate, con i pesi a meno di un
   fattore comune positivo, e promettono solo l'errore sui punti e i
   controlli dei dati; fanno eccezione i punti di controllo non usati, che
   sono quelli della spline bit per bit. Sui nodi esterni di una non
   agganciata, tenuti com'erano (#339), pesi validi possono dare un peso esatto
   non positivo (grado 3, nodi 0…9, pesi `[1,1,32,32,1,1]`, al grado 4: pesi
   esatti estremi −7/24), o un rapporto oltre `kMaxSplineWeightRatio`: allora
   `elevateDegree` dà `outOfDomain` sul grado nuovo (ingresso 1), come per un
   punto di controllo esatto oltre `kMaxCoordinate`, un ingresso fuori
   dall'uso reale (#464).
9. **Il punto più vicino** (`nearest`) considera la spline così com'è, mai il
   prolungamento, con le garanzie e la fascia di `nearest` dell'ellisse (ADR
   0017, punto 5) e in più la posizione: il punto al parametro restituito sta
   entro `kRelativeNearestError` · N dal candidato. I candidati sono gli
   estremi, i piedi delle perpendicolari e gli spigoli della curva.
10. **Determinismo:** la regola dell'ADR 0008, punto 5, senza trigonometria
    (nessuna serve). Le valutazioni con errore garantito usano gli intervalli o
    una precisione compensata, con le sole operazioni di base e la radice
    quadrata.
11. **Prestazioni**, obiettivo da misurare nella tappa con il banco di prova:
    `nearest` e `meetsRectangle` su una spline di qualche decina di punti di
    controllo in qualche decina di microsecondi, così un clic su un disegno con
    un centinaio di spline (la richiesta) sta sotto il millisecondo con il filtro
    dell'ingombro che Tecnigrafo fa già; il percorso certificato fine parte
    solo vicino alle degenerazioni. La misura entra nelle note di rilascio.
12. **Obiettivi raggiungibili adottati.** Si garantiscono il significato esatto,
    le decisioni fuori dalla fascia e gli errori dichiarati. **Non** si
    garantiscono, e restano fuori:
    - le decisioni dentro la fascia (punto 4);
    - i dati di passaggio, le tangenti e le tolleranze: la spline per punti di
      passaggio è la richiesta #326 (ADR a parte);
    - lunghezza, punto a una distanza e area: richiesta #327
      ([ADR 0020](0020-lunghezza-ellisse-e-spline.md));
    - intersezioni, tagli, tangenti, perpendicolari, curve parallele e
      raccordi: richieste #324 e #328 (ADR a parte);
    - le spline 3D, che Tecnigrafo lascia grezze.

## Contratto

Intestazione pubblica in bozza in questa pull request (ADR 0007, punto 15):

- `geom2d/include/solid_space/geom2d/spline.hpp`:
  - `kMaxSplineDegree` = 10, `kMaxSplineWeightRatio` = 2^20,
    `kRelativeSplineBand` = 2^-44;
  - `Spline`, con il significato esatto, il prolungamento e il controllo dei
    dati; `SplinePosition` (una `Location` e un parametro); `AxisBox`;
  - `magnitude` (i punti di controllo), `isClosed` (esatta), `endpoints`
    (entro `kRelativePointError`, bit per bit dai punti di controllo agganciati),
    `pointAt` (anche sulle semirette), `bounds` (verso l'esterno);
  - `meetsRectangle` e `withinRectangle`, con la loro fascia;
  - `SplineNearest` e `nearest`, con i candidati, i quattro errori garantiti e
    la fascia della scelta;
  - `part`, `insertKnot`, `elevateDegree`, con le diagnosi delle posizioni e
    dei parametri.

Le diagnosi sono quelle di `diagnosis.hpp`, senza codici nuovi: per la spline
`invalidValue`, `outOfDomain` o `degenerateCurve` con input 0; per il punto, il
parametro, gli angoli del rettangolo e le posizioni `invalidValue` o
`outOfDomain` con input 1 (e 2), più `degenerateCurve` per un pezzo ridotto a un
punto. Le funzioni sono solo dichiarate; il test
`tests/geom2d/spline_contract_test.cpp`, nel bersaglio dei test del contratto,
controlla che l'intestazione compili con le firme e le costanti dichiarate e che
`Curve` non cambi.

## Conseguenze

- Componente: `geom2d`, con un'intestazione nuova e uno strumento interno nuovo
  (`spline/` o simile: archi di Bézier razionali, valutazione con errore
  garantito, radici certificate nella base di Bernstein), che usano anche le
  valutazioni della #324, della #326, della #327 e della #328. Nessuna
  dipendenza nuova.
- **Per Tecnigrafo** (lo decide il responsabile, con le schede di PT12, PT13,
  PT15, PT17 e PT23):
  - la facciata traduce `core::Spline` in `geom2d::Spline` copiando grado, nodi,
    punti di controllo e pesi; i segnali e i dati di passaggio restano in
    Tecnigrafo;
  - il controllo di `geom2d` è più stretto di `supported()` dell'ADR 0059,
    punto 1, in tre casi: un nodo interno ripetuto più di `grado` + 1 volte, o
    `grado` + 1 volte fra due punti di controllo diversi
    (`invalidValue`), coordinate o nodi oltre `kMaxCoordinate` e pesi con un
    rapporto oltre 2^20 (`outOfDomain`). Tecnigrafo decide se una spline così
    resta non gestita o si legge senza selezione, snap e comandi;
  - la finestra che contiene usa `withinRectangle` (o `bounds`), non più
    l'inviluppo dei punti di controllo (ADR 0059, punto 3);
  - gli estremi (snap *Fine*) da `endpoints`, la scelta con un clic da
    `nearest(...).distance`, i pezzi di `BREAK` e `TRIM` da `part`, che non
    porta dati di passaggio: Tecnigrafo li toglie come dice l'ADR 0059, punto 4;
  - `SPLINEDIT` *Refine*: *Add control point* con `nearest` sul punto indicato
    e poi `insertKnot`; *Elevate order* con `elevateDegree(spline, ordine − 1)`.
- **Rischi.** Lo strumento delle spline è la parte nuova e delicata: radici
  vicine, spigoli (un nodo interno ripetuto `grado` o `grado` + 1 volte), nodi
  non agganciati, pesi molto diversi. La tappa gli dedica un pacchetto a sé, con riferimenti di
  fascia forte.
- **Pacchetti, in via indicativa** (il piano lo scrive il responsabile
  all'apertura), dopo la revisione del contratto `[0.4-C]`, ognuno con i suoi
  riferimenti: lo strumento delle spline (impegnativo); dati, estremi, punto,
  ingombro e rettangoli; `nearest`; `part`, `insertKnot` ed `elevateDegree`.
- Fuori da questa richiesta: punto 12.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti prima da un
  agente diverso da chi scrive il codice (ADR 0004), con dati in `double` come
  Tecnigrafo li darebbe:
  - i casi della richiesta (tabella sopra) e le spline di
    `autocad-spline-vertici`, `autocad-spline-razionali`,
    `autocad-spline-a-mano`, `autocad-spline-cv-a-mano`, `autocad-splinedit`
    (V1–V6), `autocad-curve-modifica` (`BREAK`), `autocad-break-lengthen`
    (B11, BK4, BP4) e `autocad-spline-snap` (`_end`, `_nea`), con i valori di
    AutoCAD come verità, confrontati con la tolleranza dichiarata
    ([ADR 0013](0013-esatto-dove-serve.md), punto 5);
  - il significato: gradi 1, 2, 3, 5 e 10, nodi agganciati e no, nodi interni
    ripetuti fino a `grado` + 1 volte (spigoli, F9 di `autocad-splinedit`), razionali con pesi da 2^-10 a 2^10, chiuse
    con i nodi agganciati e no, alle scale dell'ADR 0009;
  - il controllo dei dati: ogni diagnosi, nell'ordine;
  - `nearest`: punti fuori, sulla curva, vicino agli spigoli, alla stessa
    distanza da due tratti (fascia: il riferimento scrive le proprietà che
    valgono per ogni scelta), oltre gli estremi;
  - `meetsRectangle` e `withinRectangle`: rettangoli che tagliano, che
    contengono la curva con i punti di controllo fuori, tangenti a un lato
    (fascia), ridotti a un segmento e a un punto;
  - `part`, `insertKnot`, `elevateDegree`: numero dei punti di controllo e nodi
    come AutoCAD, la curva uguale a quella di partenza entro l'errore.
- **Il criterio della richiesta** («in Tecnigrafo una spline si sceglie con un
  clic, con la finestra che contiene la curva e con l'attraversamento, dà gli
  snap *Fine* e *Vicino*, e `BREAK` e `TRIM` danno i pezzi di AutoCAD») diventa
  un criterio di chiusura della tappa, controllato dal lato di Tecnigrafo con
  PT13 (ADR 0007, punto 11).
