# [0.4-PS3] `geom2d`: radici nella base di Bernstein (interno)

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #…
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità con
  l'aritmetica esatta; i casi di RS6a–RS8b e RS12a lo provano attraverso le
  funzioni pubbliche di PS6, PS7, PS8 e PS12
- **Contratto:** nessuna intestazione pubblica; prepara la fascia
  dell'[ADR 0019](../../adr/0019-spline-nel-piano.md), punto 4, per chi la
  usa
- **Dipende da:** —
- **Sblocca in Tecnigrafo:** nulla direttamente; attraverso PS6, PS7, PS8 e
  PS12, PT13, PT15, PT18 e PT21
- **Componente:** `geom2d`
- **Da leggere:** ADR 0019 («Che cosa lo rende possibile», Decisione, punti 4
  e 10); [ADR 0013](../../adr/0013-esatto-dove-serve.md), punto 4 (la fascia);
  `geom2d/src/exact/interval.hpp` (le operazioni e le loro prove) e
  `dyadic.hpp`; `geom2d/src/exact/polynomial.hpp` della 0.3, solo come esempio
  di strumento interno con le sue prove

## File

- `geom2d/src/bernstein.hpp`, `geom2d/src/bernstein.cpp` (nuovi, interni)
- `tests/geom2d/bernstein_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Cosa fare

Uno strumento generico, che non conosce la spline: i polinomi di una variabile
nella base di Bernstein su un intervallo di parametri, con i coefficienti come
`exact::Interval` che contengono quelli esatti, e le loro radici certificate.
PS6 (estremi dell'ingombro, lati di un rettangolo), PS7 (piedi e tangenti), PS8
(una spline con una retta, un cerchio, un'ellisse) e PS12 (la distanza di un
tratto dalla sua corda) costruiscono i loro polinomi dagli archi di Bézier di
PS2 e lo usano senza cambiarlo.

L'intestazione interna `bernstein.hpp`, documentata nel commento con le prove
accanto al codice come in `interval.cpp`:

- **il polinomio**: grado, intervallo dei parametri `[a, b]` (estremi `double`
  esatti), coefficienti intervallo; la somma, il prodotto, la derivata,
  l'elevazione del grado, la suddivisione in un parametro (de Casteljau con gli
  intervalli), il valore e l'inviluppo su un sottointervallo (l'inviluppo
  convesso dei coefficienti);
- **le radici in `[a, b]`**, in ordine, ciascuna come uno di questi esiti:
  - *radice semplice certificata*: un intervallo che contiene esattamente una
    radice esatta, dove il polinomio cambia segno, certificata con il passo di
    Krawczyk (o di Newton sugli intervalli);
  - *gruppo*: un intervallo dove il polinomio esatto ha forse più radici, o una
    radice multipla, o resta più vicino a zero della soglia data in ingresso
    per tutto l'intervallo (un tratto «quasi nullo», che chi chiama legge come
    tratto in comune o come tangenza secondo la sua fascia);
  - nessuna radice fuori da questi intervalli, garantito;
- **la soglia** è un dato di chi chiama (la sua δ, ADR 0019, punto 4, già
  tradotta sul polinomio): lo strumento non decide la fascia, dice soltanto
  dove il polinomio è certamente lontano da zero e dove no;
- **la fine**: la suddivisione si ferma al più a una profondità scritta nel
  codice e in ogni caso quando un intervallo dei parametri non si divide più in
  `double`; un intervallo che arriva lì è un gruppo. Lo strumento non si arresta
  mai e non va in ciclo (ingressi fuori dall'uso reale: CONTRATTI.md, «Buchi
  visibili e no»).

## Regole della tappa che valgono qui

- **Esatto dove serve:** lo strumento non arrotonda una decisione. Un esito
  «radice semplice» o «nessuna radice qui» è vero per il polinomio esatto; ciò
  che non sa dire è un gruppo. La fascia la applica chi chiama.
- **Determinismo** (ADR 0008, punto 5): calcolo nei `.cpp`, solo le operazioni
  di `interval.hpp`; ordine delle operazioni fisso; nessuna trigonometria.
- **Gli interni delle tappe 0.2 e 0.3** si usano senza cambiarli.
- **Interfaccia interna:** `bernstein.hpp` la usano quattro pacchetti (piano,
  «File comuni»). Scrivila completa e documentata; chi viene dopo non la
  cambia.
- File comuni: nessuno.

## Test richiesti

- `bernstein_test.cpp`, con i valori esatti calcolati con `exact/dyadic.hpp` o
  le frazioni:
  - suddivisione e valore: i coefficienti esatti stanno negli intervalli;
  - radici semplici di polinomi di grado 1–20 con radici note (diadiche e no),
    agli estremi dell'intervallo e a un ulp da essi;
  - radici doppie e triple, due radici più vicine della soglia: un gruppo che le
    contiene; due radici più lontane: due radici semplici;
  - un polinomio identicamente nullo e uno più piccolo della soglia su tutto
    l'intervallo: un gruppo che copre l'intervallo;
  - nessuna radice: nessun esito, anche con l'inviluppo che tocca zero solo ai
    primi livelli;
  - la fine: coefficienti con raggio infinito, intervalli di parametri di un
    ulp, gradi alti (100, come il prodotto di due spline di grado 10): nessun
    arresto, un gruppo.
- Le proprietà su dati generati in modo deterministico: ogni radice esatta sta
  in un esito; fuori dagli esiti il segno esatto non è mai zero.

## Fatto quando

- `bernstein.hpp` dà polinomi, operazioni, inviluppo e radici con gli esiti
  sopra, documentati con le prove accanto al codice.
- I test di unità passano su dati esatti.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
