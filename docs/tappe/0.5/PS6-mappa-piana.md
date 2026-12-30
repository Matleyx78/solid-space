# [0.5-PS6] `geom2d`: facce e contorni semplici da una mappa piana (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #521
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno medio. Revisione di Claude in fascia
  leggera
- **Impegno:** medio
- **Riferimenti:** non servono: nessun comportamento cambia; lo provano i test di
  unità e tutti i casi già obbligatori di `detectBoundary`, bit per bit
- **Contratto:** nessuna intestazione pubblica; `boundary.hpp` (passi 5 e 6) dice
  come si percorre il bordo di una faccia
- **Dipende da:** —
- **Sblocca in Tecnigrafo:** niente direttamente; con PS7 e PS10, `-HATCH` della
  0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** `geom2d/src/arrangement.hpp` («Words») e `arrangement.cpp`
  (`next`, `buildCycles`, `simpleLoops`); la scheda
  [PS6 della 0.3](../0.3/PS6-arrangiamento.md); la scheda
  [PS7](PS7-arrangiamento.md), che lo usa

## File

- `geom2d/src/planar_map.hpp`, `geom2d/src/planar_map.cpp` (nuovi, interni)
- `geom2d/src/arrangement.hpp`, `geom2d/src/arrangement.cpp` (solo per usare la
  parte estratta)
- `tests/geom2d/planar_map_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus; `arrangement_test.cpp` non si
tocca.

## Perché serve

Dato l'ordine dei pezzi intorno a ogni vertice, le facce sono pura combinatoria:
non dipendono da rette, cerchi o spline. Oggi quel codice sta dentro
`arrangement.cpp`, legato ai punti esatti. Estratto una volta, lo usano
l'arrangiamento di oggi e quello con le curve nuove (PS7), senza una seconda
copia; e PS7, che è il pacchetto più delicato, si alleggerisce.

## Cosa fare

`planar_map.hpp`, nel namespace `solid_space::geom2d::detail`, senza nessun tipo
geometrico. Nomi e firme li fissi tu.

- **Ingresso:** il numero dei vertici; i pezzi, ciascuno con i suoi due vertici
  (anche uguali); per ogni vertice i versi di percorrenza che ne escono, in
  ordine antiorario.
- **Uscita:** il gemello di un verso, il successivo lungo la faccia a sinistra, i
  cicli (numerati e ordinati come oggi), i gruppi connessi **dei pezzi**, e i
  **contorni semplici** di un ciclo: senza i pezzi che hanno la faccia dai due
  lati, divisi a ogni vertice ripassato, nell'ordine di oggi (`simpleLoops`).
- **Resta fuori** ciò che chiede geometria: quale ciclo è esterno, il verso di un
  contorno, dentro e fuori, gli ingombri.

Poi `Arrangement` usa `planar_map` al posto del suo codice. La sua interfaccia,
i numeri di vertici, pezzi, versi e cicli e ogni risultato restano gli stessi.

**I gruppi di `Arrangement` restano i suoi.** Oggi nascono dalle curve, prima che i
tratti comuni vadano a una curva sola, e sono numerati per la curva di indice
minore; una curva senza più pezzi ha ancora il suo gruppo. La mappa vede solo
pezzi e vertici, quindi non può ricostruire quella numerazione: `Arrangement`
tiene il suo calcolo (`m_groupOfCurve`, `m_holeCycle`), e i gruppi della mappa
servono a PS7.

## Regole della tappa che valgono qui

- **Niente cambia:** nessun caso, nessun test esistente e nessun bit dei
  risultati. È l'unico pacchetto della tappa che tocca un interno di una tappa
  chiusa: lo decide questo piano.
- **Prestazioni:** le due righe `detectBoundary 2400` del banco, misurate in
  Release prima e dopo sulla stessa macchina, vanno nella pull request e restano
  entro l'incertezza della misura.
- **Determinismo:** ordini fissati da indici, mai da indirizzi.
- File comuni: nessuno.

## Test richiesti

- `planar_map_test.cpp`: un triangolo; due triangoli con un vertice in comune
  (due contorni semplici); due contorni uniti da un ponte; un ramo aperto dentro
  una faccia; un cerchio con un solo vertice (pezzo da un vertice a se stesso);
  un gruppo di un solo segmento; la relazione di Eulero su griglie generate.
- `arrangement_test.cpp`, `boundary_test.cpp` e i casi del corpus passano senza
  modifiche. Non basta: il confronto con `atteso` ammette tolleranze e chiavi
  omesse.
- **Il confronto prima e dopo, bit per bit:** `solid_space_corpus_test
  --ss-results=…` sul commit di partenza e sul ramo, con lo stesso preset, sistema e
  compilatore; i due `risultati.txt` sono identici byte per byte (`cmp`). La pull
  request riporta i due commit, il preset e lo SHA-256 dei due file.
- Un test con curve doppie in cui una curva resta senza pezzi: `groupCount()` e
  `groupOfCurve()` come prima.

## Fatto quando

- `planar_map.hpp` dà cicli, gruppi e contorni semplici, e `arrangement.cpp` non
  ha più una copia di quel codice.
- I `risultati.txt` di prima e dopo sono identici, byte per byte.
- La CI è verde.
