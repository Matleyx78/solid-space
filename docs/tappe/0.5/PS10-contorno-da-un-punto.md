# [0.5-PS10] `geom2d`: `detectBoundary` con ellissi e spline

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #531
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. La revisione di Codex è mirata, in
  fascia forte, sui casi delicati di RS10a, RS10b e RS10c
- **Impegno:** alto
- **Riferimenti:** issue `[0.5-RS10a]` (#527), `[0.5-RS10b]` (#528) e `[0.5-RS10c]`
  (#529), agente codex, fascia forte; `[0.5-RS10d]` (#530), agente codex, fascia
  leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/any_region.hpp`
  (`detectBoundary`, `AnyRegionLoop`, `DetectedAnyBoundary`); usa `boundary.hpp`
  e `region.hpp`
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS1
  (#515); PS3 (#519), PS4 (#524), PS7 (#525), PS8 (#526), PS9 (#522); RS10a
  (#527), RS10b (#528), RS10c (#529), RS10d (#530)
- **Sblocca in Tecnigrafo:** `-HATCH` da un punto interno con contorni d'ellissi
  e spline (0.8.5)
- **Componente:** `geom2d`
- **Da leggere:** `any_region.hpp` (`DetectedAnyBoundary`, `detectBoundary`);
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md) («I casi
  della richiesta»; Decisione, punti 3–6 e 9); `boundary.hpp`; le schede
  [PS7](PS7-arrangiamento.md), [PS8](PS8-regola-del-contorno.md) e
  [PS9](PS9-contorni-restituiti.md) con le loro intestazioni;
  `geom2d/src/boundary.cpp` (i passi 5–7 di oggi)

## File

- `geom2d/src/any_boundary.cpp` (nuovo)
- `tests/geom2d/any_boundary_test.cpp` (nuovo)
- `tests/corpus/esegui/op_any_boundary.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.5-RS10a.txt`, `0.5-RS10b.txt`,
  `0.5-RS10c.txt` e `0.5-RS10d.txt`

Nessun `CMakeLists.txt`; `boundary.cpp` e `op_boundary.cpp` non si toccano.

## Cosa fare

Realizzare, senza cambiarla:

```cpp
[[nodiscard]] Result<DetectedAnyBoundary> detectBoundary(Point2 picked,
                                                         std::span<const AnyCurve> curves,
                                                         const robust::TolerancePolicy& policy);
```

- **Senza ellissi e spline**: la funzione di `boundary.hpp`, bit per bit, con i
  contorni portati nel tipo nuovo.
- **Altrimenti** la composizione: il controllo del punto; i passi 1–4 di PS8;
  l'arrangiamento e la faccia di PS7; `notEnclosed` con gli estremi liberi del
  primo gruppo che ne ha lungo la semiretta verso +x; `enclosed` con il contorno,
  le altre isole della faccia, i bordi esterni dei gruppi dentro il contorno
  (passo 6) e le profondità (passo 7); i contorni di PS9, nell'ordine di
  `DetectedAnyBoundary::loops`. Gli scarti ci sono con ogni esito.

Un contorno restituito si passa così com'è a `clipToRegion` e a `nestContours`.

### Casi di verifica (per RS10a, RS10b, RS10c e RS10d)

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `anyDetectBoundary` | `punto`, `curve` (elenco di curve qualsiasi; le polilinee come pezzi), `unita_in_metri`; facoltativo `prove`: elenco di punti | `esito`, `loop`, `curva_vicina`, `estremi_liberi`, `scartate`, con le chiavi di `detectBoundary` ([PS9 della 0.3](../0.3/PS9-contorno.md)) e ogni `loop` nella forma di contorno qualsiasi di PS1; con `prove`, anche `prove`: un booleano per punto, vero se sta nella regione dei contorni restituiti; oppure `diagnosi` (`dato` 0) |

`prove` serve dove la forma del contorno è libera (fascia) ma la regione no:
l'operazione taglia con `clipToRegion` una riga orizzontale per il punto. Un punto
di prova sta sempre lontano dai lati. L'operazione controlla inoltre, in ogni
caso, che `nestContours` sui contorni restituiti non ne scarti nessuno.

Tolleranze: dati copiati esatti; vertici e parametri con gli errori
dell'intestazione, calcolati sul valore esatto. Dove il numero dei pezzi cade in
una fascia, il caso scrive `esito`, `prove` e le chiavi fissate, non i pezzi.

**RS10a** (fascia forte), la regola, alle due scale dell'ADR 0009:

- estremi di una spline e di un arco d'ellisse che combaciano, entro epsilon e
  oltre (`notEnclosed` con gli estremi liberi); una spline e un arco d'ellisse
  quasi chiusi, collegati a se stessi;
- un prolungamento per tipo: arco d'ellisse, semiretta di una spline, semiretta
  che incontra la spline stessa; il primo incontro oltre epsilon;
- il punto indicato vicino a un'ellisse e a una spline (`onCurve`, con l'indice),
  e appena oltre epsilon;
- **curve di oggi in un disegno con una spline o un'ellisse lontana**: due
  estremi a distanza uguale a epsilon e un `double` oltre; un'isola a un `double`
  dal contorno: la stessa risposta di oggi.

**RS10b** (fascia forte), la topologia:

- ogni tipo di curva con ogni altro come lati vicini; tre curve in un vertice;
  una curva che finisce su un'ellisse o su una spline, da dentro e da fuori (da
  fuori il lato resta un pezzo solo);
- isole curve dentro isole curve; un'isola tangente al contorno; un contorno con
  un ponte;
- curve doppie: due spline uguali, due archi della stessa ellisse, una spline
  sul segmento (credito all'indice minore; un tratto solo). Un rettangolo con un
  lato dato due volte, come segmento e come spline dritta, **nei due ordini**: con
  il segmento prima il contorno è una `Polyline`, con la spline prima un
  `CurveLoop`; la regione è la stessa (`prove`) e l'origine del lato è l'indice
  minore;
- tangenze fra ellisse e linea e fra due ellissi, nella fascia: solo `esito` e
  `prove`.

**RS10c** (fascia forte), le decisioni #508–#510 e gli autoincroci, con i dati
delle issue e del primo verbale della PR #511:

- la spline a otto della #508, nei due occhi e fuori; la «6» e la goccia;
- **la stessa a otto, razionale**, con i pesi `[4095, 1, 1, 4095, 1]`: passa per
  (0, 0) ai parametri esatti 4095/4096 e 2 + 1/4096, e il punto (−1,5; 0) sta
  nell'occhio che passa per la cucitura. I pesi dei due tratti, scalati per
  condividere quello della cucitura, stanno in un rapporto di circa 2²³, oltre
  `kMaxSplineWeightRatio` (2²⁰): in un pezzo solo `part()` darebbe `outOfDomain`
  (la regola della #444, il cui esempio non ha autoincroci). Due pezzi, come nella
  #508;
- una spline chiusa percorsa attraverso il suo inizio (due pezzi) e intera (un
  pezzo, con i suoi `double`);
- le percorrenze ripetute: il triangolo, il quadrato percorso due volte (con
  `prove`: la regione è piena), il pareggio;
- le catene: due collegamenti, due prolungamenti consecutivi, un angolo con tre
  estremi entro δ.

**RS10d** (fascia leggera), dopo RS0:

- H1–H4 di `autocad-retini-curvi`, con i punti indicati della ricetta, e i punti
  dentro le due isole: contorni, origini, profondità, con i lati del `HATCH` come
  confronto (tipi, ordine ciclico, dati entro la tolleranza);
- curve non valide in mezzo a quelle buone, di ogni tipo; punto non valido e
  fuori dominio; un punto fuori da ogni contorno; un caso della 0.3 ripetuto con
  lo stesso risultato.

## Regole della tappa che valgono qui

- **Contratto:** nessuna intestazione pubblica cambia. Se qualcosa manca o non
  torna, fermati come dice AGENTS.md.
- **Le intestazioni di PS2, PS5–PS9, PS12, PS14 e PS15** e gli interni delle tappe chiuse si
  usano senza cambiarli.
- **Fascia:** nessun caso impone un esito libero.
- **Determinismo** (ADR 0026, punto 10).
- File comuni: nessuno; cancelli solo i file dei tuoi riferimenti.

## Test richiesti

- `any_boundary_test.cpp`, su dati generati in modo deterministico: con sole curve
  di oggi gli stessi bit; permutando le curve **senza cambiare a chi va un tratto
  condiviso** lo stesso contorno, con le origini permutate; quando cambia,
  la stessa regione e il credito alla curva che ora ha l'indice minore, anche se il
  tipo del contorno è un altro; i contorni si chiudono e le giunzioni stanno nei
  limiti dichiarati; `nestContours` sui contorni che non si toccano ritrova le
  profondità; un punto dentro il contorno e fuori dalle isole sta nella regione
  di `clipToRegion`.
- Un limite di tempo per disegni con spline uguali, vicine e sovrapposte, e il
  tempo di 2 400 curve con un centinaio nuove, nella pull request accanto
  all'obiettivo.
- I casi di RS10a, RS10b, RS10c e RS10d passano.

## Fatto quando

- `detectBoundary` è realizzata come dichiara `any_region.hpp`.
- I casi di `[0.5-RS10a]`–`[0.5-RS10d]` passano e i loro file sono cancellati da
  `in-attesa/`.
- Il job del determinismo e la CI sono verdi.

## Prova a secco dei riferimenti

L'occhio sinistro della spline a otto della #508, che attraversa la cucitura
(due pezzi):

```json
{ "versione": 1, "id": "contorno-spline-a-otto-occhio-sulla-cucitura", "componente": "geom2d",
  "ingresso": { "operazione": "anyDetectBoundary", "punto": [-1.5, 0],
    "curve": [ { "spline": { "grado": 1, "nodi": [0, 0, 1, 2, 3, 4, 4],
                             "punti_di_controllo": [[-2, -1], [2, 1], [2, -1],
                                                    [-2, 1], [-2, -1]] } } ],
    "prove": [[-1, 0], [1, 0]], "unita_in_metri": 0.001 } }
```

Negli altri: H1, con l'ellisse `8C` e la linea `8D` e il punto (40, 36).

- **Strumenti:** la curva qualsiasi della 0.4 e il contorno qualsiasi di PS1, in
  «Dipende da» dei quattro RS; il validatore di `main`. Il file lo registra RS0.
- **Dipendenze:** PS7, PS8 e PS9; PS3 e PS4 per `prove` e per il controllo dei
  contorni restituiti.
- **Regole già scritte:** la fascia locale (#506), un tratto comune una volta
  sola (#507), la cucitura (#508), le percorrenze (#509), le catene (#510);
  epsilon (ADR 0009); l'ordine dei contorni (`boundary.hpp`).
- **Risposte condivise:** nessuna: i casi di `detectBoundary` della 0.3 non
  cambiano, e Tecnigrafo la chiama ancora con `Curve`.
