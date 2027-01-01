# [0.5-PS7] `geom2d`: arrangiamento con ellissi e spline (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #525
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno molto alto. Revisione di Codex in fascia
  forte
- **Impegno:** molto alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS10b e RS10c lo provano attraverso `detectBoundary` (PS10)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  («Bands»; `detectBoundary`, passi 5–7) e `boundary.hpp` (passi 5–7); non
  realizza funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS2
  (#516); PS14 (#553); PS15 (#554); PS5 (#520); PS6 (#521)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS10, `-HATCH` della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  (Decisione, punti 4, 5 e 9; «Rischi»; «Alternative considerate», ultime tre
  sull'ellisse); [ADR 0014](../../adr/0014-contorno-e-isole-di-una-regione.md);
  `boundary.hpp` e `any_region.hpp`, passi 5–7; `geom2d/src/arrangement.hpp`,
  `any_pairs.hpp`; le schede [PS2](PS2-contorni-e-retta.md),
  [PS12](PS12-parita-lungo-una-retta.md), [PS14](PS14-tagli-e-classi.md),
  [PS15](PS15-parita-di-un-campione.md),
  [PS5](PS5-spline-con-se-stessa.md) e [PS6](PS6-mappa-piana.md) con le loro
  intestazioni; [PS10](PS10-contorno-da-un-punto.md), che lo usa

## File

- `geom2d/src/any_arrangement.hpp`, `geom2d/src/any_arrangement.cpp` (nuovi)
- `tests/geom2d/any_arrangement_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus. Se il pacchetto supera la misura
(circa 600 righe), si divide fra «Dalle curve ai pezzi» e «Le domande», con una
riga in «Modifiche al piano» decisa dal responsabile.

## Perché serve

I vertici fra due ellissi sono radici di quarto grado e quelli con una spline
non hanno una forma esatta: `arrangement.hpp`, che ordina punti con una radice
quadrata, non basta. Se ogni coppia di curve decide per conto suo dentro la
fascia, le facce possono non chiudersi (ADR 0026, «Rischi»).

## Cosa fare

Nomi e firme li fissi tu, nel namespace `solid_space::geom2d::detail`.

**Dalle curve ai pezzi.**

- **Ingresso:** curve già controllate dei passi 1–3 (segmenti, cerchi, pezzi di
  polilinea, ellissi e archi d'ellisse, spline, collegamenti, prolungamenti),
  ciascuna con il suo tratto di parametri e una precedenza (passo 5).
- **Vertici:** un vertice per ogni gruppo di punti vicini, con un riquadro
  certificato; tutte le curve che vi concorrono si giudicano insieme (#506). Una
  spline è divisa anche dove incontra se stessa (PS5).
- **Pezzi:** un tratto comune a più curve è un pezzo solo, della curva di
  precedenza più alta; un pezzo di una spline che lo percorre più volte porta
  tutte le percorrenze (#509), e la scelta la fa PS9.
- **Ordine intorno a un vertice:** letto dove i pezzi **escono dal riquadro**, non
  dalle tangenti; due pezzi che escono insieme entro la fascia vanno ordinati una
  volta sola, in modo coerente ai due capi.

**Le domande**, con `planar_map.hpp` per cicli, gruppi e contorni semplici e con
la parità di PS14 e PS15 per il resto (i lati e i vertici si danno nella loro forma esatta
o certificata, con l'indice del vertice, mai in `double`): la faccia di un
punto; il ciclo esterno di un gruppo; il verso di un contorno; un contorno dentro
un altro; il primo punto di ogni gruppo lungo la semiretta verso +x (gli estremi
liberi del passo 5).

**L'ordine dei vertici.** I vertici sono numerati per (x, y) crescente, come in
`arrangement.hpp`: esatto fra vertici esatti, deciso qui una volta sola dove c'è
una fascia. È l'ordine che PS9 usa per il primo vertice e PS10 per l'ordine dei
contorni: nessuno dei due lo ricalcola dalle coordinate arrotondate.

**Il punto da non sbagliare.** Le decisioni fra sole linee, archi, cerchi e pezzi
di polilinea restano quelle di oggi **anche in un disegno che contiene
un'ellisse o una spline**: la fascia riguarda solo i giudizi in cui un'ellisse o
una spline è coinvolta (`any_region.hpp`, «Everywhere else the outcome is
fixed»). Due vertici distinti fra segmenti, a 10⁻¹³ l'uno dall'altro, restano due
vertici: raggrupparli per vicinanza sarebbe un errore. Le forme esatte di
`carriers.hpp` e `local_order.hpp` servono anche qui.

**Prestazioni** (ADR 0026, punto 9): 2 400 curve, un centinaio nuove, in meno di
100 ms per tutto `detectBoundary`; le coppie lontane si scartano con gli ingombri
dei tratti monotoni. Spline uguali, vicine o sovrapposte terminano in tempi dello
stesso ordine.

## Regole della tappa che valgono qui

- **Contratto:** nessuna intestazione pubblica cambia. Se qualcosa manca o non
  torna, fermati come dice AGENTS.md.
- **Le intestazioni di PS2, PS5, PS6, PS12, PS14 e PS15** e gli interni delle tappe chiuse si
  usano senza cambiarli. Se la parità di PS14 e PS15 non copre un caso, fermati e dillo.
- **Determinismo** (ADR 0026, punto 10): nessun ordine da indirizzi o contenitori
  non ordinati.
- File comuni: nessuno.

## Test richiesti

- `any_arrangement_test.cpp`, con valori esatti calcolati a parte:
  - ogni tipo di curva con ogni altro come lati di una faccia; tre curve per lo
    stesso punto; un'ellisse tangente a una linea, a un'altra ellisse, a una
    spline (nella fascia: le facce si chiudono);
  - tratti comuni: due archi della stessa ellisse, una spline e il segmento su
    cui corre, due spline uguali, una spline che si ripercorre;
  - la spline a otto: tre facce, con quella illimitata;
  - **le curve di oggi accanto a una nuova**: i dati di `arrangement_test.cpp`
    con in più un'ellisse o una spline lontana danno gli stessi vertici, pezzi e
    facce; due incroci di segmenti a pochi `double` restano distinti.
- Le proprietà su dati generati in modo deterministico: la relazione di Eulero
  per gruppo; ogni ciclo si chiude; permutare le curve dà le stesse facce; un
  punto in una faccia ci resta aggiungendo curve lontane.
- Un limite di tempo per spline uguali, vicine e sovrapposte, e per 2 400 curve.

## Fatto quando

- `any_arrangement.hpp` dà vertici, pezzi, facce e le domande sopra, con le prove
  accanto al codice.
- I test di unità passano, limiti di tempo compresi.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
