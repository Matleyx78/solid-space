# [0.4-PS4] `geom2d`: risolutore certificato di due curve (interno)

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #…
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
  - *zona vicina*: un rettangolo dove le due curve restano più vicine della
    soglia data in ingresso (la δ di chi chiama) senza che si sappia dire
    quante soluzioni ci siano (una tangenza, un incrocio radente, due punti
    vicini);
  - *tratto vicino*: una catena di rettangoli consecutivi lungo le due curve
    in cui restano più vicine della soglia per un tratto di lunghezza
    positiva, con gli estremi della catena (un tratto in comune, o quasi);
  - fuori dagli esiti, nessuna soluzione esatta, garantito;
- **la stessa curva due volte** (gli autoincroci della parallela grezza in
  PS15): la diagonale dei parametri uguali non è un esito; chi chiama lo dice
  con un'opzione, e lo strumento esclude i rettangoli che la contengono
  dividendoli fino alla soglia;
- **l'ordine**: gli esiti in ordine di parametro sulla prima curva, a parità
  sulla seconda, così chi chiama li ordina come vuole la sua intestazione senza
  un altro confronto;
- **la fine**: profondità massima scritta nel codice, parametri che non si
  dividono più in `double`, inviluppi con raggio infinito: diventano zone
  vicine. Lo strumento non si arresta mai e non va in ciclo.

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
    l'autoincrocio e niente sulla diagonale;
  - la fine: inviluppi con raggio infinito, parametri di un ulp, curve lontane
    1e5 dall'origine: nessun arresto.
- Le proprietà su dati generati in modo deterministico: ogni soluzione esatta
  sta in un esito; gli esiti non si sovrappongono e sono in ordine.

## Fatto quando

- `curve_pair.hpp` dà la ricerca e gli esiti sopra, documentati con le prove
  accanto al codice.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
