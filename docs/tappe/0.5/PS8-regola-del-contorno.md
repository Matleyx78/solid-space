# [0.5-PS8] `geom2d`: collegamenti e prolungamenti con ellissi e spline (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #526
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. La revisione di Codex è mirata, in
  fascia forte, sugli estremi liberi e sul primo punto del prolungamento
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS10a lo provano attraverso `detectBoundary` (PS10)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  (`detectBoundary`, passi 1–4) e `boundary.hpp` (passi 1–4); non realizza
  funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS5 (#520)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS10, `-HATCH` della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** `any_region.hpp` e `boundary.hpp`, passi 1–4;
  [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md) (Decisione,
  punti 4 e 5); [ADR 0009](../../adr/0009-regola-delle-tolleranze-del-piano.md);
  `geom2d/src/boundary_rule.hpp` (la stessa regola, 0.3) e `any_pairs.hpp`; la
  scheda [PS5](PS5-spline-con-se-stessa.md) e la sua intestazione; la scheda
  [PS10](PS10-contorno-da-un-punto.md), che lo usa

## File

- `geom2d/src/any_boundary_rule.hpp`, `geom2d/src/any_boundary_rule.cpp` (nuovi)
- `tests/geom2d/any_boundary_rule_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus; `boundary.cpp` e
`boundary_rule.hpp` non cambiano.

## Cosa fare

I passi 1–4 di `detectBoundary` su `AnyCurve`, come `boundary_rule.hpp` li fa su
`Curve`. Nomi e firme li fissi tu, nel namespace
`solid_space::geom2d::detail`:

1. **Dati.** Gli scarti in `skipped` (input i + 1), anche per un'ellisse con un
   punto della sua ellisse intera oltre il dominio. Gli archi si convertono come
   oggi (`convertedArc`). Un arco d'ellisse e una spline aperta corrono fra i
   loro estremi arrotondati; se coincidono, la curva si toglie se sta tutta
   entro δ, altrimenti è chiusa. Gli **estremi liberi**: anche rispetto a
   un'altra parte della stessa spline (la «6»).
2. **Collegamenti** fra estremi distinti entro epsilon delle loro curve,
   compresi i due della stessa ellisse o spline aperta: è così che si chiude
   l'ellisse di H3, a cui manca un `double`.
3. **Prolungamenti:** il resto dell'ellisse, o la semiretta tangente della
   spline, fino al **primo** punto comune con un'altra curva, o con la spline
   stessa; entro epsilon, altrimenti l'estremo resta libero.
4. **Punto indicato** entro epsilon da una curva prolungata o da un
   collegamento: l'indice più basso.

L'uscita ha tutto ciò che serve a PS7 e PS10, senza dipendere dai loro tipi: le
curve con il tratto di parametri, i collegamenti, i prolungamenti **distinti**
dalla spline che prolungano (nel contorno sono segmenti con origine la curva,
#510), gli estremi ancora liberi, gli scarti, le precedenze del passo 5.

**Esatto e fascia.** Fra curve di oggi ogni confronto resta esatto, anche se il
disegno contiene un'ellisse o una spline. Dove una curva nuova è coinvolta vale
la fascia δ locale (#506); epsilon è quello dell'ADR 0009, con le M
dell'intestazione, e nessuno dei due prende il posto dell'altro.

## Regole della tappa che valgono qui

- **Contratto:** nessuna intestazione pubblica cambia. Se qualcosa manca o non
  torna, fermati come dice AGENTS.md.
- **L'intestazione di PS5** e gli interni delle tappe chiuse si usano senza
  cambiarli.
- **Determinismo** (ADR 0026, punto 10).
- File comuni: nessuno. Solo le coppie con gli ingombri vicini si calcolano.

## Test richiesti

- `any_boundary_rule_test.cpp`, con valori esatti calcolati a parte, alle due
  scale dell'ADR 0009:
  - con sole curve di oggi, gli stessi estremi liberi, collegamenti,
    prolungamenti e scarti di `applyRule()`; gli stessi con una spline lontana
    in più;
  - l'ellisse di H3 (collegata a se stessa) e la spline chiusa di H4 (nessun
    estremo); una spline quasi chiusa entro epsilon e oltre;
  - un arco d'ellisse prolungato fino a una linea; una spline la cui semiretta
    incontra un'altra curva, o se stessa; il primo incontro oltre epsilon (resta
    libero) anche se un'altra curva è vicina;
  - la «6»; una curva ridotta a meno di δ; il punto indicato a epsilon da
    un'ellisse, da una spline e da un prolungamento.

## Fatto quando

- `any_boundary_rule.hpp` dà i passi 1–4 come sopra, documentati.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
