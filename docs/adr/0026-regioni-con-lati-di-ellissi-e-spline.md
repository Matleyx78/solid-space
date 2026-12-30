# ADR 0026: Regioni, contorni e righe dei retini con lati di ellissi e spline

- **Stato:** Accettato
- **Data:** 2026-12-29
- **Corretto:** 2026-12-30 — decisioni della revisione del contratto #505
  sulla scala locale della fascia (#506), sulla parità (#507), sulla
  cucitura (#508), sulle percorrenze multiple (#509) e sulle catene di
  collegamenti (#510).
- **Richiesta:** #329 — da Tecnigrafo: tappa 0.8.5 (nata nel piano della 0.8.2,
  Matleyx78/tecnigrafo#1079)
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.5, per Tecnigrafo 0.8.5, gemella anticipata (scheda da scrivere
  all'apertura)

## Richiesta

I retini di AutoCAD con lati d'ellisse o di spline (tipi di lato 3 e 4 del DXF)
restano non gestiti in Tecnigrafo, e `-HATCH` non trova un contorno fatto anche
di ellissi e spline. Servono le tre risposte che ci sono già per linee, archi,
cerchi e polilinee: il contorno e le isole intorno a un punto, l'annidamento dei
contorni scelti (compresi un'ellisse intera e una spline chiusa) e le parti di
una riga del motivo dentro la regione. Senza OCCT, deterministiche, senza
peggiorare i contorni che non hanno curve nuove. Il testo completo è nella issue
#329; in Tecnigrafo il bisogno sta nell'ADR 0061, punto 4.

## Valutazione

- **Spetta a solid-space.** Sono le decisioni degli
  [ADR 0014](0014-contorno-e-isole-di-una-regione.md) e
  [0015](0015-parti-di-una-curva-dentro-una-regione.md) con due tipi di curva in
  più.
- **Esiti 1 e 2 esclusi da un vincolo già preso:** `geom2d` compila senza OCCT
  ([ADR 0008](0008-componente-geom2d.md), punto 4; ADR 0030 di Tecnigrafo,
  punto 5; [ADR 0007](0007-tappe-su-richiesta.md), punto 8).
- **Esito 3**, in `geom2d`, con un'intestazione nuova. Nessuna dipendenza nuova.
- **Che cosa c'è già.** Dalla 0.4 le intersezioni di ogni coppia di curve, i
  tagli lungo un'ospite e i pezzi di una spline
  ([ADR 0019](0019-spline-nel-piano.md),
  [ADR 0021](0021-intersezioni-e-tagli-con-ellissi-e-spline.md)); dalla 0.3
  l'arrangiamento, la parità e il taglio, tutti su rette e cerchi con
  l'aritmetica esatta. La correzione delle prestazioni che la richiesta chiede
  prima, la #304, è chiusa dal 2026-11-27.
- **Che cosa manca:**
  1. **un tipo per il contorno**: `Loop` è un cerchio o una polilinea;
  2. **la parità** con lati d'ellisse e di spline, e nei vertici fra lati che
     non combaciano al bit;
  3. **l'arrangiamento** con vertici che non sono più punti con una radice
     quadrata, e con curve su cui le decisioni hanno una fascia;
  4. **gli autoincroci di una spline**, che l'ADR 0021, punto 11, ha lasciato
     fuori perché nessun comando li chiedeva: una spline a otto divide il piano
     in due occhi, e senza l'incrocio il contorno intorno a un punto è
     sbagliato.
- **Su che cosa si basa:** il testo della richiesta, l'ADR 0061 e la scheda
  della 0.8.5 di Tecnigrafo (da `main`, `ee3a277`), il codice di `main`
  (`6569be1`) e `autocad-retini-curvi.dxf` di `Matleyx78/dxf-test-file` (SHA-256
  `d4f67949…b35`, lo stesso della guida di Tecnigrafo).

### Prove eseguite (2026-12-29)

Con un programma fuori dal repository, le funzioni di `main` e i dati di H1–H4
(GCC 13.3, `-O2`, macchina virtuale da 2,1 GHz):

- **I lati di AutoCAD non combaciano al bit.** In H2 due dei quattro vertici
  hanno un vuoto, di 1,1e-14 e 2,1e-14. In H1 l'entità `ELLIPSE` finisce in
  (15; 30,000000000000018) e la linea comincia in (15; 30). In H3 l'ellisse
  «intera» ha il parametro finale 6,283185307179585, un `double` sotto 2π: per
  `ellipse.hpp` è un arco a cui mancano 1e-15 (Tecnigrafo la riconosce come
  intera alla lettura). Un contorno di lati ha quindi bisogno di dire che cosa
  c'è fra un lato e il successivo.
- **Contare gli incroci non basta.** Con `intersectAlong` una riga per il
  vertice (15; 30) di H1, a 120°, incontra un lato solo: chi alterna dentro e
  fuori a ogni taglio la terrebbe dentro la regione fino all'infinito. È la
  classe esatta delle parti dell'ADR 0015, punto 3, che manca.
- **Il verso dei lati.** AutoCAD gira in senso antiorario: in H2 scrive la
  spline rovesciata (punti di controllo e nodi invertiti), in H1 l'ellisse
  com'è. L'ellisse di `geom2d` gira solo in senso antiorario, quindi il verso
  va detto a parte.
- **Quanto costa oggi.** Una riga contro i lati di H1, H2, H3 e H4 (da due a
  cinque), con una chiamata a `intersectAlong` per riga: 28, 111, 49 e 93 µs. Un retino di
  256 righe costerebbe da 7 a 28 ms solo per i tagli. Una coppia ellisse–retta
  31 µs, spline–retta 96, ellisse–ellisse 157, spline–ellisse 221,
  spline–spline 2 944.

**Non verificato:** nessun prototipo dell'arrangiamento, quindi le prestazioni
sono un obiettivo. Non si è provato in AutoCAD come `HATCH` divide un lato curvo
toccato dall'esterno da un'altra curva, né che cosa fa con una spline che si
incrocia da sola.

### I casi della richiesta

I punti indicati sono esempi; i valori li scrive il pacchetto di riferimenti.

| Caso | Risposta del contratto |
|---|---|
| H1, punto (40, 35) | `enclosed`: un `CurveLoop` di due pezzi, la linea e l'arco d'ellisse con i suoi `double`; il vuoto di 1,8e-14 è una giunzione, non un terzo lato |
| H2, punto (140, 25) | `enclosed`: un `CurveLoop` di quattro pezzi, tre segmenti e la spline intera, con `reversed` vero |
| H3, punto fra il rettangolo e l'ellisse | il rettangolo come `Polyline` (profondità 0) e l'ellisse come `CurveLoop` di un pezzo (profondità 1), anche con il parametro finale di un `double` sotto 2π |
| H4, punto fra il rettangolo e la spline | come H3, con la spline chiusa con i suoi `double` |
| H3 e H4, punto dentro l'isola | `enclosed`: il contorno è l'ellisse, o la spline; nessuna isola |
| rettangolo ed ellisse intera, o spline chiusa, scelti come oggetti | `nestContours`: profondità 0 e 1 |
| le righe di H1–H4 (`ANSI31`, `ANSI37`, `NET`) | `clipToRegion` con i contorni letti dal file o trovati: i tratti dentro la regione e fuori dalle isole; una riga per un vertice con un vuoto dà un tratto solo o nessuno, mai uno aperto |
| una riga tangente a un'ellisse nei `double` dati | la tocca (esatto): il tratto non si spezza |
| una riga tangente a una spline | nella fascia: un tratto, o due separati da un vuoto piccolissimo |
| una spline che si incrocia da sola, punto in un occhio | `enclosed`: l'occhio, un `CurveLoop` di un pezzo con entrambi gli estremi nell'incrocio, oppure di due pezzi che si incontrano anche all'inizio della spline chiusa se l'occhio lo attraversa |
| un contorno curvo con un vuoto più largo della tolleranza | `notEnclosed`, con gli estremi liberi, come oggi |

## Alternative considerate

- **Esito 1 o 2 (OCCT):** esclusi (sopra). **Esito 4:** il bisogno spetta qui.
- **Cambiare `Loop`, o mettere ellisse e spline in `Curve`:** ogni funzione
  accettata che li prende dovrebbe dire che cosa fa con loro, e Tecnigrafo
  troverebbe alternative nuove dove non se le aspetta. Come per gli ADR 0017,
  0019 e 0021, una variante nuova non cambia niente di accettato.
- **Approssimare i lati curvi con archi o segmenti** e usare le funzioni di
  oggi: contorni e righe diversi da AutoCAD vicino ai lati, e i lati veri da
  riscrivere nel DXF andrebbero persi (già scartata dall'ADR 0061 di
  Tecnigrafo).
- **Rifiutare un contorno con un vuoto fra due lati**, o chiuderlo solo entro
  la tolleranza: AutoCAD li lascia (H2), gli estremi di un arco d'ellisse sono
  comunque arrotondati, e la tolleranza porterebbe una diagnosi e una fascia in
  più. La giunzione segue la regola di
  `Polyline` presa come chiusa. Se un vuoto grande è accettabile lo decide
  Tecnigrafo, che controlla già i lati alla lettura.
- **Un lato per ogni collegamento anche quando basta una giunzione:** H1
  avrebbe tre lati invece dei due di AutoCAD, uno lungo 1,8e-14.
- **Un lato per ogni tratto dell'arrangiamento**, anche per ellissi e spline:
  un'altra curva che tocca l'ellisse dall'esterno la dividerebbe, e con una
  spline la divisione dipenderebbe dalla fascia.
- **Decisioni esatte per l'ellisse anche in `detectBoundary`:** gli estremi di
  un arco d'ellisse non sono `double`, i vertici fra due ellissi sono radici di
  quarto grado, e la distanza del punto indicato da un'ellisse si confronta con
  epsilon solo con polinomi di grado ancora più alto. Gli archi di cerchio, lì,
  hanno già una fascia (ADR 0014, punto 3).
- **Ospiti curvi in `clipToRegion`:** nessuno li chiede; i motivi sono fatti di
  righe. Con soli ospiti diritti, un'ellisse chiede radici di secondo grado e
  le decisioni restano esatte a poco prezzo.
- **Una funzione per una famiglia di righe parallele:** sposterebbe qui una
  parte del motivo (già scartata dall'ADR 0015). La realizzazione riconosce da
  sé le righe parallele (Decisione, punto 9).
- **Una libreria esistente:** le ragioni degli ADR 0014 e 0021.

## Decisione

1. **Un'intestazione nuova in `geom2d`, `any_region.hpp`**, con i tipi
   `CurveLoopPiece`, `CurveLoop`, `AnyLoop`, `AnyRegionLoop` e
   `DetectedAnyBoundary`, `toAnyLoop` e i sovraccarichi di `detectBoundary`,
   `nestContours` e `clipToRegion`. Nessuna intestazione accettata cambia.
2. **`CurveLoop`** è una sequenza di curve qualsiasi, ognuna con il suo verso
   (`reversed`). Fra la fine di un pezzo e l'inizio del successivo, se sono
   punti diversi, c'è una **giunzione**: il segmento fra i due, che fa parte
   del contorno. Un `CurveLoop` è quindi sempre chiuso, come una `Polyline`
   presa come chiusa. Gli estremi sono quelli di `endpoints()`. L'interno è
   pari-dispari.
3. **Senza curve nuove, niente cambia:** quando nessuna curva è un'ellisse o una
   spline, e nessun contorno è un `CurveLoop`, ogni funzione dà il risultato di
   quella di oggi, bit per bit. Le funzioni di oggi restano per chi le chiama
   già.
4. **Le fasce**, larghe δ = `kRelativeSplineBand` · N come nell'ADR 0019,
   punto 4. Per ogni giudizio geometrico N è il massimo delle magnitudini
   delle sole curve coinvolte e dei valori assoluti delle coordinate dei
   punti coinvolti. Le curve che concorrono allo stesso vertice si considerano
   insieme per una decisione coerente. Una curva lontana e ininfluente lascia
   la fascia com'è. Un esito è libero dove cambierebbe spostando fino a δ:
   - i punti di controllo di una spline, in tutte e tre le funzioni;
   - un estremo arrotondato di un pezzo (arco, arco d'ellisse, spline non
     agganciata), in `nestContours` e `clipToRegion`;
   - centro e semiassi di un'ellisse, in `detectBoundary`, come già gli archi.

   In `nestContours` e `clipToRegion` l'ellisse resta **esatta**, tangenze
   comprese. Curve con un tratto esattamente in comune si spostano insieme.
   In `detectBoundary` quel tratto conta una volta nell'arrangiamento. In
   `nestContours` e `clipToRegion` ogni percorrenza dei contorni dati conta
   per la parità. Un esito libero resta coerente con uno spostamento ammesso
   dei dati, con contorni chiusi e tratti finiti.

   La fascia dell'ellisse in `detectBoundary` è un'eccezione, decisa dal
   responsabile il 2026-12-30, alla sua decisione del 2026-12-01 nella #329
   («linee, archi, cerchi ed ellissi restano esatti»).
5. **`detectBoundary`** ha i sette passi dell'ADR 0014, con queste aggiunte:
   l'arco d'ellisse e la spline aperta corrono fra i loro estremi arrotondati;
   i collegamenti chiudono anche i due estremi della stessa curva; il
   prolungamento segue l'ellisse, o la semiretta della spline; una spline si
   divide dove si incrocia o si tocca da sola, e un suo estremo si collega
   anche alla spline stessa. Se un tratto è accreditato a una spline che lo
   percorre più volte, si sceglie il passaggio che tiene insieme più tratti
   consecutivi della spline in un pezzo nel verso del contorno, rispettando
   il taglio all'inizio della spline chiusa (punto 6). A parità si confrontano
   in ordine esatto gli estremi inferiori degli intervalli parametrici delle
   percorrenze e si sceglie il minore.
   Il pezzo segue la percorrenza scelta, preservando la parità del contorno.
6. **I contorni restituiti.** Un contorno senza lati d'ellisse o di spline è un
   `Circle` o una `Polyline` come oggi. Gli altri sono `CurveLoop`, in senso
   antiorario, dal vertice minore:
   - i tratti diritti sono `Segment`, quelli circolari `PolylineSegment` con il
     bulge;
   - ellissi e spline restano nel verso dei dati, con `reversed` se il contorno
     le percorre al contrario; un pezzo che è tutta la curva ha i suoi `double`,
     un altro ha i parametri dell'ADR 0021 o viene da `part()`;
   - i tratti consecutivi della stessa ellisse o spline sono un pezzo solo; un
     tratto che passa per l'inizio di una spline chiusa ne dà due, perché
     `part()` lì può non avere risposta (pesi oltre il dominio, #444).
     L'occhio chiuso da un autoincrocio è un pezzo con entrambi gli estremi
     nell'incrocio, oppure due se passa per l'inizio della spline chiusa.
     Il pezzo che coincide con tutta la spline conserva i suoi `double`;
   - tra due pezzi elencati, una giunzione implicita rappresenta un singolo
     collegamento o prolungamento di spline. Rappresenta anche una catena
     di tratti consecutivi, di collegamento o di prolungamento di spline,
     se ogni suo punto dista al più il δ locale dalla giunzione rettilinea
     fra gli estremi della catena. Se un punto dista di più, la catena si
     conserva come lati `Segment` espliciti in ordine di percorrenza.
     I collegamenti hanno origine `LoopPieceSource::link`. I prolungamenti
     hanno origine `LoopPieceSource::curve`, entrambi gli indici della spline
     e `reversed` vero se il contorno li percorre contro il verso della spline.
     La scelta è libera dove cambia spostando i dati entro la fascia del
     punto 4. Una giunzione rappresenta anche un pezzo i cui punti sono tutti
     entro δ da un estremo, salvo i collegamenti e i prolungamenti che la
     regola della catena conserva come lati espliciti.
7. **`nestContours`** ha le definizioni dell'ADR 0014, punto 7, con i contorni
   di ogni tipo: un'ellisse intera e una spline chiusa sono `CurveLoop` di un
   pezzo. Due contorni identici sono in conflitto `same`.
8. **`clipToRegion`** prende **solo ospiti diritti** (`Segment`, presi com'è o
   come rette intere) e ha i tre passi e i due elenchi dell'ADR 0015. Due
   contorni identici si annullano nella parità della regione. Dove la riga
   incontra una spline il punto sta entro `kRelativeNearestError` · N,
   altrove valgono gli errori di oggi.
9. **Prestazioni**, obiettivi da misurare nella tappa con il banco di prova sul
   computer del responsabile, in Release:
   - senza curve nuove, le righe del banco di `clipToRegion`, `detectBoundary`
     e `nestContours` restano quelle della chiusura della #304 (6,8 ms, 26 ms
     e 30 ms), entro l'incertezza della misura;
   - `clipToRegion`: 256 righe su una regione con dieci lati curvi in meno di
     10 ms. Le righe di una famiglia sono parallele: la distanza di un lato
     curvo da loro è una sola funzione del parametro, da preparare una volta
     per famiglia;
   - `detectBoundary`: 2 400 curve, di cui un centinaio fra ellissi e spline,
     in meno di 100 ms;
   - **ogni chiamata termina in tempi di questo ordine anche con spline uguali,
     vicine o sovrapposte**: è il difetto della #466, che qui bloccherebbe il
     clic del retino.
10. **Determinismo:** la regola dell'ADR 0008, punto 5.
11. **Obiettivi raggiungibili adottati.** Si garantiscono le decisioni fuori
    dalle fasce, gli errori dichiarati e i risultati di oggi senza curve nuove.
    **Non** si garantiscono, e restano fuori:
    - gli esiti dentro le fasce (punto 4);
    - i limiti dell'ADR 0014, punto 10: niente `HPGAPTOL`, e le isole che
      toccano da dentro il loro gruppo;
    - lo stesso primo lato e la stessa divisione dei lati di AutoCAD: lo stesso
      contorno, con gli stessi lati nei casi H1–H4 (i lati diritti di un
      contorno toccati da un'altra curva si dividono, come oggi);
    - ospiti curvi con lati d'ellisse o di spline (punto 8);
    - i punti di autoincrocio come funzione pubblica: li usa solo
      `detectBoundary`.

## Contratto

Intestazione pubblica in bozza in questa pull request (ADR 0007, punto 15):

- `geom2d/include/solid_space/geom2d/any_region.hpp`:
  - `CurveLoopPiece`, `CurveLoop`, `AnyLoop`, `toAnyLoop`, con il significato
    esatto, le giunzioni e il controllo dei dati;
  - `AnyRegionLoop` (con `LoopPieceOrigin` di `region.hpp`) e
    `DetectedAnyBoundary` (con `BoundaryOutcome`, `OpenEnd` e `SkippedInput`);
  - `detectBoundary`, con le aggiunte ai passi, la forma dei contorni e gli
    errori: ogni pezzo entro `kRelativeLoopError` · max(M, S) del tratto esatto;
  - `nestContours`, con `ContourNesting` di `boundary.hpp`;
  - `clipToRegion`, con `RegionClipping` di `clipping.hpp`: punti e posizioni
    entro gli errori di oggi, ed entro `kRelativeNearestError` · max(N, |p|) su
    una spline o vicino a un estremo arrotondato.

Le diagnosi sono quelle di `diagnosis.hpp`, senza codici nuovi. Come oggi, solo
un punto indicato non valido dà una diagnosi (`invalidValue` o `outOfDomain`,
input 0); curve, contorni e righe non validi si elencano. Un `CurveLoop` senza
pezzi, o con soli pezzi ridotti a un punto, è `degenerateCurve`. Nessuna costante
nuova. Le funzioni sono solo dichiarate; il test
`tests/geom2d/any_region_contract_test.cpp`, nel bersaglio dei test del
contratto, controlla le firme, che `Loop` non cambi e che gli elenchi di `Curve`
e di `Loop` chiamino ancora le funzioni accettate.

## Conseguenze

- Componente: `geom2d`, con un'intestazione nuova; `region.hpp`, `boundary.hpp` e
  `clipping.hpp` non cambiano. Nessuna dipendenza nuova.
- **Per Tecnigrafo** (lo decide il responsabile, con le schede della 0.8.5):
  - un retino con lati curvi letto dal file diventa un `CurveLoop`, un pezzo per
    lato nell'ordine del file. **Serve il verso di percorrenza** di ogni lato:
    se un arco d'ellisse orario si porta in senso antiorario (ADR 0061,
    punto 1), il verso va in `reversed`, altrimenti le giunzioni unirebbero gli
    estremi sbagliati;
  - le righe del motivo passano come `Segment` invece che come `Curve`; un
    retino senza lati curvi può restare sulla funzione di oggi;
  - nel retino nuovo un `CurveLoop` diventa un contorno a lati: `Segment` lato
    1, `PolylineSegment` lato 2, `Ellipse` lato 3 (con il verso nel gruppo
    73), `Spline` lato 4, invertita da Tecnigrafo con `reversedSpline()` quando
    `reversed` è vero, come fa AutoCAD in H2;
  - i dati di passaggio di una spline (gruppi 97, 11, 12, 13) non passano da
    qui: Tecnigrafo li riprende dall'entità, con l'origine del pezzo, quando il
    pezzo è la spline intera.
- **Rischi.**
  - **L'arrangiamento con le fasce** è il punto delicato: se ogni coppia di
    curve decide per conto suo dentro la fascia, le facce possono non chiudersi.
    La strada proposta è un vertice per ogni gruppo di punti vicini, con un
    riquadro certificato, e l'ordine dei pezzi letto dove escono dal riquadro
    invece che dalle tangenti.
  - **Le prestazioni misurate in modo indicativo da PS17** della 0.4
    ([note di rilascio](../rilasci/0.4.md)): `intersectAlong` di una spline con
    10 cerchi intorno a 18 ms, spline con spline 380 µs, lunghezza di
    un'ellisse 13 ms. Contorni e tagli non usano le lunghezze d'arco; le coppie
    di spline sì, e chiedono i riquadri dei singoli tratti.
  - **Gli autoincroci**: una spline si divide in tratti monotoni in x e in y,
    che non si incrociano da soli; i tratti consecutivi si toccano sempre, e il
    loro punto comune non è un incrocio.
- **Pacchetti, in via indicativa** (il piano lo scrive il responsabile
  all'apertura), dopo la revisione del contratto `[0.5-CS]`:
  1. il formato dei casi per `CurveLoop` e i sovraccarichi (onda 0);
  2. la parità con lati curvi e giunzioni, poi `clipToRegion`: **per primo**,
     perché sblocca la catena dei retini di Tecnigrafo (righe, poi DXF, poi
     `-HATCH`);
  3. `nestContours`, sulla stessa parità;
  4. gli autoincroci e i tratti monotoni di una spline;
  5. l'arrangiamento con ellissi e spline (impegnativo, fascia forte);
  6. `detectBoundary`: collegamenti, prolungamenti, contorni restituiti;
  7. il banco delle prestazioni e i documenti.

  I gruppi 2–3 e 4–5 non dipendono l'uno dall'altro e vanno in parallelo.
- **Modifiche al piano 0.5 da registrare alla stesura.** Le schede
  interessate recepiscono le decisioni #506–#510, con i casi della revisione
  del contratto #505 per i riferimenti.
- Fuori da questa richiesta: punto 11; i motivi, i tratteggi, le sfumature e la
  lettura e scrittura del DXF, che sono di Tecnigrafo.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti prima da un
  agente diverso da chi scrive il codice (ADR 0004), con dati in `double` come
  Tecnigrafo li darebbe:
  - H1–H4 di `autocad-retini-curvi.dxf`: il contorno e le isole da un punto
    interno, con i lati di AutoCAD come verità (tipi, ordine ciclico, dati entro
    la tolleranza), e i tratti delle righe dei loro motivi;
  - contorni: ogni tipo di curva con ogni altro come lati vicini; estremi che
    combaciano, entro la tolleranza e oltre; un arco d'ellisse e una spline
    quasi chiusi; una curva che finisce su un'ellisse o su una spline, da dentro
    e da fuori; curve doppie; spline a otto, a «6» e a goccia; isole curve
    dentro isole curve; una spline chiusa percorsa attraverso il suo inizio;
  - annidamento: ellissi e spline una dentro l'altra, che si toccano da dentro e
    da fuori (esatto fra ellissi), che si attraversano, uguali;
  - righe: per un vertice con una giunzione, tangenti a un'ellisse, lungo un
    lato diritto, in una regione con un'isola curva, in un `CurveLoop` che si
    incrocia; giunzioni lunghe;
  - il controllo dei dati e gli elenchi degli scartati;
  - alle scale dell'ADR 0009. Dove un caso cade in una fascia il riferimento
    scrive le proprietà che valgono per ogni scelta, non il risultato.
- **Valori attesi** indipendenti dal programma: con le ellissi, aritmetica
  esatta (come per l'ADR 0017); con le spline, `mpmath` a precisione alta e la
  tolleranza dell'errore garantito ([ADR 0013](0013-esatto-dove-serve.md),
  punto 5).
- **Proprietà**, provate dai test del pacchetto su dati generati in modo
  deterministico: con sole curve di `curves.hpp`, gli stessi bit delle funzioni
  di oggi; permutando le curve, lo stesso contorno; i contorni restituiti si
  chiudono, e le loro giunzioni stanno nei limiti dichiarati; `nestContours` sui
  contorni restituiti che non si toccano ritrova le loro profondità; la somma
  dei tratti di molte righe parallele approssima l'area della regione.
- **Tempo:** un limite per ogni caso con spline uguali, vicine o sovrapposte,
  come per la #466.
- **Determinismo:** il job della CI che confronta i risultati fra i sistemi (ADR
  0008, punto 5) include questi casi.
- **Criteri di chiusura**, dal «quando è soddisfatta» della richiesta:
  - [ ] su questi casi `detectBoundary`, `nestContours` e `clipToRegion` danno
    gli stessi risultati, bit per bit, sui sistemi della CI;
  - [ ] le righe del banco senza curve nuove non peggiorano, e gli obiettivi del
    punto 9 sono misurati;
  - [ ] il responsabile verifica dal lato di Tecnigrafo che i retini con lati
    curvi di AutoCAD si leggono, si disegnano con le righe di AutoCAD e si
    riscrivono, e che `-HATCH` dà i retini dei casi di prova.
