# ADR 0020: Lunghezza d'arco, punto a una distanza e area di ellissi e spline

- **Stato:** Accettato
- **Data:** 2026-12-01
- **Corretto:** 2026-12-01 — decisioni della revisione del contratto
  (#333), ingressi fuori dall'uso reale: il limite della distanza su una
  spline è il `double` di `length()`, con la fascia attorno alla lunghezza
  esatta (#340); la fascia di un giro intero per la sovrapposizione di
  `LENGTHEN` su un'ellisse (#341). Dove il testo sotto dice altro vale
  `arc_length.hpp`.
- **Richiesta:** #327 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1079
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4, per Tecnigrafo 0.8.2 (scheda da scrivere all'apertura)

## Richiesta

Tecnigrafo non sa misurare un'ellisse né una spline: mancano la lunghezza nel
pannello Proprietà, lo snap *Medio* della spline, `LENGTHEN` sugli archi
d'ellisse e sulle spline, l'area di un'ellisse e di una spline chiusa. Chiede la
lunghezza d'arco con un errore dichiarato, il punto a una distanza data da un
estremo (anche oltre la fine di un arco d'ellisse, lungo la sua ellisse), l'area,
e il prolungamento di una spline come lo fa `EXTEND` di AutoCAD, se i dati di
AutoCAD lo determinano. Il testo completo è nella issue #327; blocca PT13, PT18,
PT22 e PT23 della 0.8.2 di Tecnigrafo.

## Valutazione

- **Spetta a solid-space:** lunghezze, punti a una distanza e aree di curve
  libere sono costruzioni geometriche del piano, compito di `geom2d`
  ([ADR 0008](0008-componente-geom2d.md)). L'ADR 0060 di Tecnigrafo, punto 6,
  tiene in Tecnigrafo le lunghezze di linee, archi e polilinee, e chiede qui
  quelle degli archi d'ellisse e delle spline.
- **Esiti 1 e 2 esclusi da un vincolo già preso:** `geom2d` compila senza OCCT
  ([ADR 0008](0008-componente-geom2d.md), punto 4; ADR 0030 di Tecnigrafo,
  punto 5; [ADR 0007](0007-tappe-su-richiesta.md), punto 8).
- **Esito 3**, in `geom2d`, con un'intestazione nuova, `arc_length.hpp`, sopra
  `ellipse.hpp` e `spline.hpp` ([ADR 0019](0019-spline-nel-piano.md)). Nessuna
  dipendenza nuova.
- **Sono costruzioni, non decisioni.** La lunghezza di un'ellisse è un
  integrale ellittico, quella di una spline un integrale della velocità, che non
  ha una forma chiusa: si calcolano con un errore dichiarato, come i punti e le
  stazioni di oggi (ADR 0013, punto 1). Per l'ellisse ci sono metodi a
  convergenza rapidissima (la media aritmetico-geometrica di Gauss, la serie di
  Gauss-Kummer) o la quadratura; per la spline la quadratura di Gauss-Legendre
  adattiva arco per arco, con il resto stimato dalle derivate sugli intervalli
  (lo strumento delle spline dell'ADR 0019). L'errore dichiarato, 2^-40
  relativo, è ben sopra l'arrotondamento e ben sotto le quattro cifre di
  AutoCAD. L'area è l'integrale di (x dy − y dx) / 2: π · a · b per l'ellisse
  intera, un integrale di un polinomio sugli archi non razionali di una spline.
- **Il prolungamento della spline è determinato dai dati di AutoCAD:** un
  tratto dritto lungo la tangente all'estremo, con il parametro che continua
  (ADR 0019, Valutazione e punto 3; X4 di `autocad-curve-modifica`, X2 e X3 di
  `autocad-curve-modifica-2`). Sta nel significato della spline e in `part()`
  di `spline.hpp`: questa intestazione non lo ripete.
- **`LENGTHEN` sulle spline solo accorcia.** AutoCAD rifiuta *DElta*,
  *Percent*, *Total* più lungo e *DYnamic* su una spline aperta (y 600 e 660
  di `autocad-curve-modifica`; L15 e L18 di `autocad-break-lengthen`; ADR 0060
  di Tecnigrafo, punto 6, da `main` `34e8a1d`): il punto a una distanza lungo una spline serve solo dentro la
  curva. Oltre la fine serve solo per l'arco d'ellisse, lungo la sua ellisse.
- **Su che cosa si basa:** il testo della richiesta; l'ADR 0060 di Tecnigrafo
  e i DXF di prova di AutoCAD. **Prove eseguite** con uno script di prova fuori
  dal repository, sulle righe `Current length` di `autocad-break-lengthen`:
  L3 (arco d'ellisse, 33.6047), L8 (ellisse intera, 72.4463) e L4 (spline
  aperta, 55.4623) tornano alle quattro cifre con un integratore numerico
  qualsiasi. **L9** (spline chiusa, 82.5787 per AutoCAD) dà invece 82.57846 con
  due integrazioni indipendenti (quadratura adattiva e spezzata di 200 000
  lati) della curva com'è nel file, che è quella dei punti di passaggio con la
  tangente salvata, rifatta entro 6e-14: AutoCAD misura quella spline con uno
  scarto di 2,4e-4 (3e-6 relativo). Lo snap `_mid` di `autocad-spline-snap` è
  il punto a metà della lunghezza d'arco, anche sulle chiuse e sulle razionali
  (pull request 28 di dxf-test-file).
- **Non verificato:** nessun prototipo, quindi i costi sono un obiettivo da
  misurare (Decisione, punto 7). Le aree di AutoCAD non sono nei file di prova
  (la cronologia non le scrive): il riferimento è π · a · b e l'integrale
  calcolato in modo indipendente. Che AutoCAD dia per un arco d'ellisse l'area
  fra l'arco e la corda: lo fa per le polilinee aperte, per l'arco d'ellisse va
  provato (Verifica).

### I casi della richiesta

| Caso | Risposta del contratto |
|---|---|
| `LENGTHEN` *DElta* 4,2, *Percent* 117, *Total* 47,3 su un arco d'ellisse (y 600–720 di `autocad-curve-modifica`) | `length` e `pointAtDistance` dall'estremo scelto, con distanza negativa per allungare; il parametro nuovo dell'arco in `EllipseStation::parameter` |
| *Total* 47,3 su una spline aperta (più corta) | `pointAtDistance` dall'estremo opposto a quello che si accorcia, poi `part` (ADR 0019) |
| *DElta*, *Percent*, *Total* più lungo, *DYnamic* su una spline | rifiutati da Tecnigrafo come AutoCAD: `pointAtDistance` su una spline non va oltre la lunghezza (`outOfDomain`) |
| X3 e X4 (`EXTEND` di un arco d'ellisse e di una spline) | l'ellisse prolungata è quella intera (ADR 0017); la spline prolungata è `part` con una posizione sulla semiretta (ADR 0019, punto 3); i punti d'arrivo sono intersezioni (#324) |
| righe `Current length` L3, L4, L8, L9 | `length`: le prime tre alle quattro cifre di AutoCAD; L9 82,5785, contro 82,5787 di AutoCAD (sopra) |
| `_mid` di `autocad-spline-snap` | `pointAtDistance(spline, start, length / 2)` |
| area di un'ellisse intera e di una spline chiusa (pannello Proprietà) | `area` |

## Alternative considerate

- **Esito 1 o 2 (OCCT):** esclusi dall'ADR 0008, punto 4, e dall'ADR 0030 di
  Tecnigrafo, punto 5. `GCPnts_AbscissaPoint` di OCCT darebbe lunghezze e punti
  a una distanza, ma `core` di Tecnigrafo non lo usa.
- **Esito 4:** il bisogno spetta a solid-space (sopra).
- **Lunghezze esatte o con l'errore dei punti (2^-48):** la lunghezza di
  un'ellisse o di una spline non è un numero algebrico dei dati; garantire
  2^-48 con una quadratura chiede molti più nodi per niente. Con 2^-40 il
  confronto con le quattro cifre di AutoCAD resta largo per ogni disegno del
  dominio.
- **Lunghezza calcolata da Tecnigrafo sulla spezzata dello schermo:** dipende
  dallo zoom e dalla tolleranza in pixel, e lo snap *Medio* non starebbe sulla
  curva.
- **Imitare lo scarto di AutoCAD su L9:** non si sa come AutoCAD misuri, e
  un solo caso non basta a ricavarlo; il contratto dà la lunghezza vera.
- **Punto a una distanza oltre la fine anche per la spline:** AutoCAD non lo
  usa (sopra); il prolungamento di `EXTEND` lo dà già `part`.

## Decisione

1. **Un'intestazione nuova in `geom2d`, `arc_length.hpp`**, con le costanti
   `kRelativeLengthError` e `kRelativeAreaError` (2^-40), l'enumerazione
   `MeasuredFrom`, i tipi `EllipseStation` e `SplineStation` e le funzioni
   `length`, `pointAtDistance` e `area`, ciascuna per `Ellipse` e per `Spline`.
   Nessuna intestazione accettata cambia: le nuove funzioni sovraccaricano
   `length` di `curves.hpp` con tipi che `Curve` non accetta.
2. **Lunghezza:** la lunghezza d'arco della curva com'è (mai il prolungamento),
   entro `kRelativeLengthError` · max(M, L); la spline chiusa si misura una
   volta intorno.
3. **Punto a una distanza sull'ellisse:** da uno dei due estremi, verso
   l'interno per una distanza positiva, verso l'esterno lungo l'ellisse per una
   negativa; restituisce il punto, il parametro nel senso di `Ellipse` in
   [0, `kFullTurn`) (il nuovo parametro che `LENGTHEN` scrive) e la `Location`.
   Il punto è quello esatto a una distanza spostata al più dell'errore della
   lunghezza, entro `kRelativePointError`; vicino a un estremo la `Location` è
   libera nella fascia di quello stesso errore (ADR 0013, punto 4). Una distanza
   più lunga dell'ellisse fa un altro giro: se l'arco nuovo si sovrappone a sé
   stesso lo decide Tecnigrafo con `length`.
4. **Punto a una distanza sulla spline:** dentro la curva, da 0 alla lunghezza
   di `length` compresa (oltre: `outOfDomain`); restituisce il punto e la sua
   `SplinePosition` (ADR 0019), con il parametro che porta `part` e
   `pointAt` sul punto entro l'errore. Agli estremi esatti (distanza 0 o la
   lunghezza di `length`) il punto è quello di `endpoints`, bit per bit.
5. **Area:** l'ellisse intera, π · a · b; un arco d'ellisse, la regione fra
   l'arco e la corda; una spline chiusa, la regione che racchiude; una aperta,
   la regione chiusa dalla corda dalla fine all'inizio. È il valore assoluto
   dell'area con segno, entro `kRelativeAreaError` · M².
6. **Determinismo:** la regola dell'ADR 0008, punto 5. Nodi e pesi della
   quadratura sono costanti scritte nel codice (`double` dichiarati), non
   calcolati con la libreria standard; nessuna trigonometria salvo quella
   deterministica di `robust`: `sinCos` per gli estremi dell'ellisse e `atan2`
   per il parametro di un punto.
7. **Prestazioni**, obiettivo da misurare nella tappa: `length` di una spline
   di qualche decina di punti di controllo e `pointAtDistance` in qualche
   decina di microsecondi, così lo snap *Medio* e il pannello Proprietà non si
   sentono. La misura entra nelle note di rilascio.
8. **Obiettivi raggiungibili adottati.** Si garantiscono gli errori dichiarati.
   **Non** si garantiscono, e restano fuori:
   - lo scarto di AutoCAD sulle spline chiuse (L9): Tecnigrafo mostra la
     lunghezza vera, che può differire dalla quarta cifra di AutoCAD;
   - la lunghezza, il punto a una distanza e l'area delle curve di `curves.hpp`,
     che Tecnigrafo calcola già;
   - il punto a una distanza oltre gli estremi di una spline (punto 4).

## Contratto

Intestazione pubblica in bozza in questa pull request (ADR 0007, punto 15):

- `geom2d/include/solid_space/geom2d/arc_length.hpp`:
  - `kRelativeLengthError` = 2^-40, `kRelativeAreaError` = 2^-40;
  - `length(const Ellipse&)` e `length(const Spline&)`;
  - `MeasuredFrom`, `EllipseStation`, `SplineStation` e le due
    `pointAtDistance`, con gli errori e le fasce delle posizioni;
  - `area(const Ellipse&)` e `area(const Spline&)`.

Le diagnosi sono quelle di `diagnosis.hpp`, senza codici nuovi: per la curva
quelle di `ellipse.hpp` e `spline.hpp` (input 0); per la distanza
`invalidValue` (non finita) o `outOfDomain` (oltre `kMaxCoordinate`
sull'ellisse, fuori da [0, lunghezza] sulla spline), con input 1. Le funzioni
sono solo dichiarate; il test `tests/geom2d/spline_contract_test.cpp` controlla
anche queste firme e costanti.

## Conseguenze

- Componente: `geom2d`, con un'intestazione nuova; usa lo strumento delle spline
  dell'ADR 0019 e la parametrizzazione dell'ellisse dell'ADR 0017. Nessuna
  dipendenza nuova.
- **Per Tecnigrafo** (lo decide il responsabile, con le schede di PT13, PT18,
  PT22 e PT23):
  - lunghezza e area del pannello Proprietà da `length` e `area`, anche per
    l'ellisse;
  - `LENGTHEN` su un arco d'ellisse: `pointAtDistance` dall'estremo più vicino
    al clic, con la distanza negativa per allungare, e il parametro nuovo
    nell'arco; su una spline: `pointAtDistance` e `part` per *Total* più corto,
    gli altri modi rifiutati come AutoCAD;
  - lo snap *Medio* della spline da `pointAtDistance(spline, start, length / 2)`;
  - L9 di `autocad-break-lengthen` non è un riferimento alle quattro cifre: il
    caso confronta con la lunghezza vera, con una nota.
- **Rischi:** la stima del resto della quadratura sulle spline con spigoli o
  con pesi molto diversi; la si spezza agli spigoli e agli archi, e la
  certificazione la verificano i riferimenti con integrazioni indipendenti.
- **Pacchetti, in via indicativa** (il piano lo scrive il responsabile
  all'apertura), dopo la revisione del contratto `[0.4-C]` e lo strumento
  delle spline (ADR 0019): uno, lunghezze, punti a una distanza e aree di
  ellisse e spline, con i suoi riferimenti.
- Fuori da questa richiesta: punto 8.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti prima da un
  agente diverso da chi scrive il codice (ADR 0004), con valori attesi
  indipendenti dal programma:
  - le righe `Current length` di `autocad-break-lengthen` (L3, L4, L8, con la
    tolleranza delle quattro cifre; L9 con la lunghezza vera e una nota) e i
    `LENGTHEN` di `autocad-curve-modifica` (y 600–720) sugli archi d'ellisse e
    sulla spline, con i punti d'arrivo di AutoCAD;
  - `_mid` di `autocad-spline-snap`, con i punti di AutoCAD;
  - lunghezze di ellissi da valori noti (la circonferenza dell'ellisse di
    semiassi 2 e 1, e un cerchio come ellisse di rapporto 1), di spline di grado
    1 (la spezzata) e di archi di Bézier di lunghezza nota, alle scale dell'ADR
    0009;
  - aree: π · a · b, il cerchio, il segmento ellittico fra arco e corda, spline
    chiuse che rifanno un poligono (grado 1) o un cerchio razionale;
  - le diagnosi di `pointAtDistance` ai limiti: 0, la lunghezza, un ulp oltre.
- **Da provare in AutoCAD**, nella prima seduta utile, solo se il responsabile
  lo vuole: l'area di un arco d'ellisse nelle Proprietà di AutoCAD (fra l'arco
  e la corda?). Se differisce, un'issue `contratto`.
- **Il criterio della richiesta** («`LENGTHEN` su archi d'ellisse e spline, lo
  snap *Medio* della spline ed `EXTEND` di una spline danno i valori di AutoCAD,
  il pannello mostra lunghezza e area») diventa un criterio di chiusura della
  tappa, controllato dal lato di Tecnigrafo con PT22 (ADR 0007, punto 11).
