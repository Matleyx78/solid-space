# [0.5-PS11] Banco delle prestazioni e stato del contratto

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #532
- **Difficoltà:** facile
- **Agente:** codex
- **Modello e impegno:** leggero; impegno medio. Revisione di Claude in fascia
  leggera
- **Impegno:** medio
- **Riferimenti:** non servono: il banco misura e non cambia il comportamento; il
  resto sono documenti
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`; non
  cambia niente
- **Dipende da:** PS3 (#519), PS4 (#524), PS10 (#531)
- **Sblocca in Tecnigrafo:** niente
- **Componente:** prove (`tests/prestazioni/`) e documenti
- **Da leggere:** [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md),
  punto 9; `tests/prestazioni/README.md` e `banco.cpp`, di cui segui lo schema;
  `docs/ARCHITETTURA.md` («Dove si trova cosa»)

## File

- `tests/prestazioni/banco.cpp`
- `tests/prestazioni/README.md`
- `docs/ARCHITETTURA.md`
- `tests/corpus/README.md` (solo il rimando alle schede con il vocabolario)

## Cosa fare

1. **Banco**, con lo schema di oggi (dati deterministici dal seme, tabella
   Markdown, nessuna soglia che fa fallire la CI), righe nuove con l'obiettivo
   accanto:
   - `clipToRegion` di 256 righe su una regione con dieci lati curvi: meno di
     10 ms;
   - `detectBoundary` con 2 400 curve, di cui un centinaio fra ellissi e spline:
     meno di 100 ms;
   - `nestContours` di un centinaio di contorni fra ellissi e spline: la
     crescita, senza soglia;
   - `detectBoundary` e `clipToRegion` con due spline uguali, due vicine e una
     che si ripercorre: tempi dello stesso ordine.

   Le righe di oggi restano come sono: servono al confronto con la chiusura della
   #304 (6,8 ms, 26 ms e 30 ms).
2. **`ARCHITETTURA.md`:** una riga per ogni parte interna nuova
   (`loop_sides.*`, `line_parity.*`, `spline_self.*`, `planar_map.*`,
   `any_arrangement.*`, `any_boundary_rule.*`, `any_loop_builder.*`), e la frase
   sulle intestazioni del contratto con la tappa 0.5.
3. **`tests/corpus/README.md`:** il rimando alle schede con le chiavi delle
   operazioni, anche a quelle della tappa 0.5.

## Regole della tappa che valgono qui

- Nessuna intestazione pubblica cambia; il banco usa solo le API pubbliche e non
  entra in CTest; nessun `CMakeLists.txt` cambia.
- I casi in `tests/corpus/casi/` e `in-attesa/` non si toccano.

## Test richiesti

- Il banco si compila nella CI ed esce con 0 in una prova in Release; la pull
  request riporta la tabella, con sistema e processore, come indicazione (la
  misura vera la fa il responsabile: piano, sezione 7).

## Fatto quando

- Il banco ha le righe nuove e il suo README le descrive con gli obiettivi.
- `ARCHITETTURA.md` e il README dell'archivio dicono lo stato a fine tappa.
- La CI è verde.
