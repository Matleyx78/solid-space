# [0.4-PS4] `geom2d`: risolutore certificato di due curve (interno)

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #373
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i
  casi di RS8a, RS8b, RS15a–RS15c, RS16a e RS16b lo provano attraverso
  `intersect` (PS8), `offsetCurve` (PS15) e `fillet` (PS16)
- **Contratto:** nessuna intestazione pubblica; prepara la fascia
  dell'[ADR 0021](../../adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md),
  punto 5, per chi la usa
- **Dipende da:** —
- **Sblocca in Tecnigrafo:** nulla direttamente; attraverso PS8, PS15 e PS16,
  PT13, PT18, PT19 e PT20
- **Componente:** `geom2d`
- **Da leggere:** ADR 0021 («Che cosa lo rende possibile», Decisione, punti 5
  e 6); [ADR 0022](../../adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md)
  (Decisione, punti 3 e 7: chi lo userà); `geom2d/src/exact/interval.hpp`;
  [PS3](PS3-bernstein.md), la scheda sorella (le radici di una variabile), per
  non rifare le stesse cose

## File

- `geom2d/src/curve_pair.hpp`, `geom2d/src/curve_pair.cpp` (nuovi, interni)
- `tests/geom2d/curve_pair_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Cosa fare

Uno strumento generico per i punti comuni di due curve parametriche piane, date
ciascuna da chi chiama come una funzione che, per un intervallo di parametri,
restituisce con errore garantito l'inviluppo dei suoi punti e della sua prima
derivata, e il punto e la derivata a un parametro (gli intervalli di
`exact/interval.hpp`). Non conosce la spline né l'ellisse: le valutazioni le
danno PS2 (gli archi di una spline), PS15 (la parallela grezza) e PS16 (le
curve parallele dei raccordi).

L'intestazione interna `curve_pair.hpp`, documentata nel commento con le prove
accanto al codice:

- **la ricerca**: due rettangoli di parametri che si scartano quando gli
  inviluppi non si toccano, si suddividono quando si toccano (prima la curva
  con il parametro più lungo), fino alla certificazione o alla soglia;
- **gli esiti**, ciascuno con i due rettangoli di parametri:
  - *incrocio certificato*: un rettangolo che contiene esattamente una
    soluzione esatta, dove le due curve si incrociano, certificata con il passo
    di Krawczyk in due variabili;
  - *zona vicina*: un rettangolo in cui è **certificato** che ogni punto di
    ciascuna curva sta entro la soglia data in ingresso (la δ di chi chiama)
    dall'altra curva, senza che si sappia dire quante soluzioni ci siano (una
    tangenza, un incrocio radente, due punti vicini);
  - *tratto vicino*: una catena di zone vicine consecutive lungo le due curve,
    per un tratto di lunghezza positiva, con gli estremi della catena (un
    tratto in comune, o quasi);
  - *cella non risolta*: un rettangolo che lo strumento non ha potuto né
    scartare, né certificare, né dichiarare vicino, con il motivo: i parametri
    non si dividono più in `double`, oppure un inviluppo con raggio infinito.
    **Non è una zona vicina** e chi chiama non la legge come tale;
  - fuori dagli esiti, nessuna soluzione esatta, garantito;
- **le celle non risolte, a valle** (PS8, PS15, PS16), senza allargare le fasce
  del contratto: parametri che non si dividono più sono i parametri che i
  `double` non sanno tenere (#337, `SplinePosition`): chi chiama prende il
  punto a quel parametro con l'errore che `SplinePosition` dichiara e decide su
  quel punto come su un punto isolato; un inviluppo infinito nasce solo da un
  ingresso fuori dall'uso reale (overflow), e chi chiama lo tratta come dice
  CONTRATTI.md, «Buchi visibili e no»: niente arresti, la scelta più semplice
  scritta nell'intestazione con **Revisione del contratto: da fare** e fissata
  da un test. Una cella non risolta per altri motivi non deve esistere: non c'è
  un limite di profondità a parte, la suddivisione si ferma solo per i due
  motivi sopra;
- **la stessa curva due volte** (gli autoincroci della parallela grezza in
  PS15): la diagonale dei parametri uguali non è un esito; chi chiama lo dice
  con un'opzione. Un rettangolo che tocca la diagonale si scarta solo quando
  la curva è certificata iniettiva sull'unione dei suoi due intervalli di
  parametri (l'inviluppo della prima derivata non contiene lo zero e sta in un
  cono di apertura minore di un angolo piatto); altrimenti si divide, così un
  autoincrocio con parametri distinti vicino alla diagonale resta un esito;
- **l'ordine**: gli esiti in ordine di parametro sulla prima curva, a parità
  sulla seconda, così chi chiama li ordina come vuole la sua intestazione senza
  un altro confronto;
- **la fine**: la suddivisione finisce sempre, perché ogni intervallo di
  parametri in `double` si divide un numero finito di volte; le celle che
  arrivano in fondo sono celle non risolte con il loro motivo. Lo strumento non
  si arresta mai e non va in ciclo.

La fascia la applica chi chiama: lo strumento dice dove le curve sono
certamente lontane, dove si incrociano una volta sola, e dove sono vicine.

## Regole della tappa che valgono qui

- **Esatto dove serve:** un esito «incrocio certificato» o «nessuna soluzione
  qui» è vero per le curve esatte; ciò che non sa dire è una zona o un tratto
  vicino.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, solo le operazioni
  di `interval.hpp`; ordine delle suddivisioni fisso; nessuna trigonometria.
- **Gli interni delle tappe 0.2 e 0.3** si usano senza cambiarli.
- **Interfaccia interna:** `curve_pair.hpp` la usano tre pacchetti (piano,
  «File comuni»). Scrivila completa e documentata; chi viene dopo non la
  cambia.
- File comuni: nessuno.

## Test richiesti

- `curve_pair_test.cpp`, con curve di prova scritte nel test (segmenti,
  parabole, cerchi in forma razionale, cubiche di Bézier) e i valori esatti
  calcolati a parte:
  - incroci netti, uno e più, anche agli estremi dei parametri: incroci
    certificati, uno per soluzione;
  - tangenze, incroci radenti, due incroci più vicini della soglia: zone
    vicine che li contengono;
  - due curve con un tratto in comune, e due che restano entro la soglia per
    un tratto senza toccarsi: tratti vicini con gli estremi giusti;
  - una curva con un cappio, contro se stessa con l'opzione della diagonale:
    l'autoincrocio e niente sulla diagonale; un cappio piccolo, con
    l'autoincrocio in una cella che tocca la diagonale (parametri distinti ma
    vicini): l'autoincrocio c'è;
  - una zona vicina è sempre certificata: su ogni zona restituita, la
    distanza fra le curve calcolata a parte sta sotto la soglia;
  - la fine: inviluppi con raggio infinito e parametri di un ulp danno celle
    non risolte con il loro motivo, mai zone vicine; curve lontane 1e5
    dall'origine: nessun arresto.
- Le proprietà su dati generati in modo deterministico: ogni soluzione esatta
  sta in un esito; gli esiti non si sovrappongono e sono in ordine.

## Fatto quando

- `curve_pair.hpp` dà la ricerca e gli esiti sopra, documentati con le prove
  accanto al codice.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
