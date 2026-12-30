# [0.5-PS9] `geom2d`: costruzione dei contorni restituiti (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #522
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. La revisione di Codex è mirata, in
  fascia forte, sulla scelta delle percorrenze e sulle catene
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS10b, RS10c e RS10d lo provano attraverso `detectBoundary` (PS10)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  (`AnyRegionLoop`; `detectBoundary`, «The returned loops» ed «Errors»); non
  realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS10, `-HATCH` della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** `any_region.hpp` (`AnyRegionLoop`, «The returned loops»);
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md) (Decisione,
  punti 5 e 6); le issue
  [#508](https://github.com/Matleyx78/solid-space/issues/508),
  [#509](https://github.com/Matleyx78/solid-space/issues/509) e
  [#510](https://github.com/Matleyx78/solid-space/issues/510), con i loro dati, e
  il primo verbale della
  [PR #511](https://github.com/Matleyx78/solid-space/pull/511); `spline.hpp`
  (`part`); `geom2d/src/boundary_rule.hpp` (`arcBulge`, `stretchMiddle`) e
  `boundary.cpp` (`LoopBuilder`); la scheda [PS10](PS10-contorno-da-un-punto.md)

## File

- `geom2d/src/any_loop_builder.hpp`, `geom2d/src/any_loop_builder.cpp` (nuovi)
- `tests/geom2d/any_loop_builder_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus; `boundary.cpp` non cambia.

## Perché serve

Le regole sulla forma di un contorno (#508, #509, #510) sono già scritte e non
hanno bisogno dell'arrangiamento: lavorano su una sequenza di tratti. A sé, il
pacchetto parte il primo giorno, e PS10 resta la composizione.

## Cosa fare

Da un **contorno semplice già trovato** all'`AnyRegionLoop` che
`detectBoundary` restituisce (la profondità la mette PS10). Nomi e firme li fissi
tu, nel namespace `solid_space::geom2d::detail`.

**Ingresso**, definito qui: i tratti in senso antiorario, ciascuno con la fonte
(curva, collegamento o prolungamento), gli indici, il tratto di parametri, il
verso, i due vertici; per un tratto che una
spline percorre più volte, tutte le percorrenze in ordine esatto di parametro. Più
le curve date. Un vertice porta il suo **posto nell'ordine per (x, y)**, già
deciso da PS7, il punto arrotondato con il suo errore, e la forma esatta quando
c'è. Nessun tipo di PS7: i test costruiscono l'ingresso a mano.

**Il vertice minore** si sceglie con quel posto, mai con le coordinate
arrotondate, anche in un contorno che mescola curve di oggi e nuove. Resta da
confrontare solo il punto di mezzo di un tratto circolare oltre mezzo giro, che
non è un vertice dell'arrangiamento: con la forma esatta e la torre di radici
(`exact/tower.hpp`), come fa `boundary.cpp`, oppure, contro un vertice senza forma
esatta, con la fascia.

**Uscita**, nell'ordine in cui l'intestazione la descrive:

- **nessun tratto d'ellisse o di spline**: un `Circle` o una `Polyline`, come
  oggi (vertice minore, tratti oltre mezzo giro divisi in due, collegamenti come
  segmenti);
- **altrimenti un `CurveLoop`**, dal primo pezzo che comincia al vertice minore o
  dopo:
  1. **percorrenze** (#509): quella che tiene insieme più tratti consecutivi
     nel verso del contorno, rispettando la cucitura; a parità l'estremo inferiore
     dell'intervallo più piccolo;
  2. **unione** dei tratti consecutivi della stessa ellisse o spline; due pezzi
     se passano per l'inizio di una spline chiusa, salvo che sia tutta la spline
     (#508);
  3. **pezzi**: `Segment`, `PolylineSegment` con il bulge, `Ellipse` nel verso
     dei dati con `reversed`, `Spline` con `part()`; un pezzo che è tutta la
     curva ha i suoi `double`, anche se la spline è stata prolungata;
  4. **catene** (#510): collegamenti e prolungamenti fra due pezzi elencati sono
     una giunzione se ogni loro punto sta entro il δ locale dalla giunzione,
     altrimenti restano `Segment` espliciti con la loro origine;
  5. un tratto tutto entro δ da un suo estremo non si elenca (salvo il punto 4);
     un contorno senza pezzi non si restituisce;
- le **origini**, una per pezzo, con il verso rispetto alla curva data;
- la sequenza dei punti che ordina i contorni a pari profondità.

Ogni pezzo sta entro `kRelativeLoopError` · max(M, S) dal tratto esatto, e ogni
contorno passa il controllo dei dati di `nestContours` e `clipToRegion` così
com'è.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` non cambia, commenti compresi. Se qualcosa manca
  o non torna, fermati come dice AGENTS.md.
- **Gli interni** delle tappe chiuse si usano senza cambiarli.
- **Tre o più percorrenze** che coprono in parte gli stessi tratti sono un ingresso
  fuori dall'uso reale (verbale della #511): la scelta più semplice, fissata da
  un test.
- **Determinismo** (ADR 0026, punto 10).
- File comuni: nessuno.

## Test richiesti

- `any_loop_builder_test.cpp`, con i tratti scritti a mano:
  - H1 (due pezzi, una giunzione) e H2 (quattro, la spline intera con `reversed`
    vero e i suoi `double`);
  - i due occhi della #508: uno e due pezzi; tutta la spline chiusa: un pezzo;
  - il triangolo della #509 (`part` da 2 a 4), il quadrato percorso due volte (un
    giro solo), il pareggio del verbale della #511 (l'intervallo [0, 1], con
    `reversed` vero);
  - la catena di due collegamenti della #510 e i due prolungamenti consecutivi
    della #511 (segmenti espliciti, con le origini giuste); l'angolo con tre
    estremi entro δ (una giunzione);
  - contorni senza curve nuove, uguali a quelli di `detectBoundary` di oggi;
  - due vertici distinti con gli stessi `double`: comincia da quello con il posto
    minore, in un contorno misto e in una polilinea.
- Le proprietà: la fine di ogni pezzo e l'inizio del successivo distano quanto la
  loro giunzione può; ruotare la sequenza d'ingresso non cambia il risultato.

## Fatto quando

- `any_loop_builder.hpp` costruisce i contorni come dice `any_region.hpp`.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
