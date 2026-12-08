# [0.4-PS17] Banco delle prestazioni e stato del contratto

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #409
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno medio. La revisione di Claude è
  leggera
- **Riferimenti:** non servono: il banco misura e non cambia il comportamento;
  il resto sono documenti
- **Contratto:** usa tutte le intestazioni della tappa; non ne cambia nessuna
- **Dipende da:** PS5 (#376), PS9 (#388), PS11 (#394), PS12 (#397), PS13
  (#400), PS15 (#405), PS16 (#408), PS18 (#470), PS19 (#484), PS20
  (#488): gli ultimi pacchetti di ogni catena, così ogni funzione pubblica della
  tappa è unita
- **Sblocca in Tecnigrafo:** niente
- **Componente:** prove (`tests/prestazioni/`) e documenti
- **Da leggere:** il punto «Prestazioni» degli ADR
  [0019](../../adr/0019-spline-nel-piano.md) (11),
  [0020](../../adr/0020-lunghezza-ellisse-e-spline.md) (7),
  [0021](../../adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md) (10),
  [0022](../../adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md)
  (10) e [0023](../../adr/0023-spline-per-punti-di-passaggio.md) (9);
  `tests/prestazioni/README.md` e `banco.cpp`, di cui segui lo schema;
  `docs/ARCHITETTURA.md` («Dove si trova cosa»); la sezione 6 del
  [piano](../0.4-spline-e-curve-libere.md), per sapere che i pacchetti sono
  uniti

## File

- `tests/prestazioni/banco.cpp`
- `tests/prestazioni/README.md`
- `docs/ARCHITETTURA.md`
- `tests/corpus/README.md` (solo il rimando alle schede con il vocabolario)

## Cosa fare

1. **Banco**, con lo stesso schema delle tappe 0.2 e 0.3 (dati deterministici
   dal seme, nessuna libreria di benchmark, tabella Markdown, nessuna soglia che
   fa fallire la CI), righe nuove con l'obiettivo dell'ADR accanto:
   - `nearest` e `meetsRectangle` su una spline di qualche decina di punti di
     controllo, e un gruppo di clic su un centinaio di spline (ADR 0019,
     punto 11: qualche decina di microsecondi; il gruppo sotto il
     millisecondo);
   - `length` e `pointAtDistance` di una spline e di un'ellisse (ADR 0020,
     punto 7: qualche decina di microsecondi);
   - `intersect` spline–curva non degenere e spline–spline; un `intersectAlong`
     con una decina di bordi curvi su un'ospite spline (ADR 0021, punto 10: le
     coppie in qualche decina di microsecondi, il taglio sotto il
     millisecondo);
   - `offsetCurve` di un'ellisse e di una spline, un `fillet` con una spline,
     `tangentsFrom` e `perpendicularFeet` (ADR 0022, punto 10: la parallela e il
     raccordo in qualche millisecondo, gli snap in qualche decina di
     microsecondi);
   - `fitSpline` con qualche decina di punti, con tolleranza 0 e diversa da 0
     (ADR 0023, punto 9: qualche decina di microsecondi; con la tolleranza sotto
     il millisecondo).
2. **`ARCHITETTURA.md`, «Dove si trova cosa»:** una riga per le parti interne
   nuove (`spline_meaning.*`, `bernstein.*`, `curve_pair.*`, `any_pairs.*`,
   `spline_feet.hpp`, `cubic_approximation.*`) e la frase sulle intestazioni del
   contratto con la tappa 0.4.
3. **`tests/corpus/README.md`:** dove rimanda alle schede delle tappe per le
   chiavi delle operazioni, anche a quelle della tappa 0.4.

## Regole della tappa che valgono qui

- **Contratto:** nessuna intestazione pubblica cambia (le intestazioni della 0.4
  non hanno un commento di stato da aggiornare).
- Il banco usa solo le API pubbliche e non entra in CTest; nessun
  `CMakeLists.txt` cambia (il target c'è già).
- I casi in `tests/corpus/casi/` e `in-attesa/` non si toccano.

## Test richiesti

- Il banco si compila nella CI sui tre sistemi ed esce con 0 in una prova
  locale in Release; la pull request riporta la tabella di quella prova, con
  sistema e processore, come indicazione (la misura vera la fa il
  responsabile, piano, sezione 7).

## Fatto quando

- Il banco ha le righe nuove e il suo README le descrive con gli obiettivi.
- `ARCHITETTURA.md` e il README dell'archivio dicono lo stato a fine tappa.
- La CI è verde.
