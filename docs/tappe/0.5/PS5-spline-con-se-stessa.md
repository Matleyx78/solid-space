# [0.5-PS5] `geom2d`: tratti e autoincroci di una spline (interno)

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #520
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia forte
- **Impegno:** alto
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i casi
  di RS10a e RS10c lo provano attraverso `detectBoundary` (PS10)
- **Contratto:** usa `geom2d/include/solid_space/geom2d/any_region.hpp`
  (`detectBoundary`, passi 1, 3 e 5 per la spline con se stessa); non realizza
  funzioni pubbliche
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa)
- **Sblocca in Tecnigrafo:** niente direttamente; con PS10, `-HATCH` della 0.8.5
- **Componente:** `geom2d` (interno)
- **Da leggere:** [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («Che cosa manca», punto 4; Decisione, punti 5 e 9; «Rischi»); `any_region.hpp`
  (`detectBoundary`, passi 1, 3 e 5); gli interni `spline_meaning.hpp`,
  `bernstein.hpp`, `curve_pair.hpp` («The same curve twice»),
  `free_offset_pair.hpp` (come si porta quel risolutore su tipi neutri) e
  `spline_pairs_near.hpp`;
  [ADR 0024](../../adr/0024-due-spline-vicine-o-con-un-tratto-in-comune.md); le
  schede [PS7](PS7-arrangiamento.md) e [PS8](PS8-regola-del-contorno.md), che lo
  usano

## File

- `geom2d/src/spline_self.hpp`, `geom2d/src/spline_self.cpp` (nuovi, interni)
- `tests/geom2d/spline_self_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Perché serve

Una spline a otto divide il piano in due occhi, e l'ADR 0021, punto 11, aveva
lasciato fuori gli autoincroci perché nessun comando li chiedeva. Senza, il
contorno intorno a un punto è sbagliato. È anche il posto in cui una spline
sovrapposta a se stessa può non finire mai: la #466, che qui bloccherebbe il
clic del retino.

## Cosa fare

Nomi e firme li fissi tu, nel namespace `solid_space::geom2d::detail`;
l'intestazione li documenta, con le prove accanto al codice. Da una
`SplineMeaning`, e facoltativamente dalle semirette del prolungamento:

- i **tratti monotoni** in x e in y, con i parametri di divisione come
  intervalli certificati: uno solo non si incrocia da sé, e ha un ingombro
  stretto che serve a scartare le coppie;
- gli **incontri con se stessa**: ogni incrocio e ogni contatto fra due
  parametri distinti, come coppia di intervalli certificati, in ordine di
  parametro; anche un estremo che cade su un'altra parte della curva (una spline
  a «6») e una semiretta che incontra la spline stessa;
- i **tratti percorsi più volte**, con **tutte** le percorrenze di ciascuno:
  intervallo di parametri e verso, in ordine esatto di parametro. Le usa la
  scelta della #509; due percorrenze diverse hanno intervalli che non si
  sovrappongono;
- **non** sono incontri: il punto comune di due tratti consecutivi, uno spigolo,
  un tratto fermo, l'inizio e la fine coincidenti di una spline chiusa.

**Fascia.** δ = `kRelativeSplineBand` · N, con N della sola spline. Un incrocio
netto fuori dalla fascia è certificato, uno per soluzione; una tangenza con se
stessa o due rami vicini sono una zona dentro la quale l'esito è libero ma
deterministico. Un tratto è «percorso più volte» quando lo è entro la fascia.

**La fine.** Ogni chiamata termina in tempi da clic, anche con una spline che
ripercorre un suo tratto curvo o che corre vicina a se stessa. Il risolutore con
`sameCurve` da solo non basta: sui tratti sovrapposti divide in celle lunghe
√(soglia / curvatura) (ADR 0024). Le coppie di archi diversi quasi paralleli
passano prima dal confronto dei coefficienti, come fa `nearPairs()`; se quella
funzione non si presta a due archi della stessa spline, il metodo lo scegli tu e
lo scrivi nel commento.

I tempi da clic valgono per l'**uso reale** ([CONTRATTI.md](../../CONTRATTI.md),
«Ingressi fuori dall'uso reale»). Per una curva generata che ne sta fuori basta
che la chiamata finisca: il limite accettato è quello dichiarato in
[`spline_self.hpp`](../../../geom2d/src/spline_self.hpp), «The end» (per esempio
un arco di grado 10 ripercorso sei volte, che si incrocia, con pesi disordinati:
fino a circa 15 s). Vale anche per [PS7](PS7-arrangiamento.md),
[PS8](PS8-regola-del-contorno.md) e [PS10](PS10-contorno-da-un-punto.md), che
usano questo interno, e chi rivede non riapre casi generati dello stesso tipo
(decisione del responsabile del 2026-12-31, #520).

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` e `spline.hpp` non cambiano, commenti compresi.
- **Interfaccia interna:** la usano PS7 e PS8; scrivila completa e documentata.
- **Gli interni** delle tappe chiuse si usano senza cambiarli.
  `spline_meaning.hpp` e `curve_pair.hpp` dichiarano tutti e due
  `detail::IntervalPoint`: non si includono nello stesso sorgente.
- **Determinismo** (ADR 0008, punto 5): calcolo nel `.cpp`; ordine fisso;
  nessuna trigonometria.
- File comuni: nessuno.

## Test richiesti

- `spline_self_test.cpp`, con valori esatti calcolati a parte:
  - la spezzata a otto della #508 (incrocio in (0, 0) ai parametri 0,5 e 2,5) e
    un otto cubico; una spline a «6», con l'estremo sulla curva; una a goccia
    (chiusa, nessun incontro); un cappio piccolo, con i due parametri vicini;
  - la spezzata della #509 (AB percorso tre volte, con i versi giusti) e una
    chiusa che percorre due volte lo stesso quadrato; una curva che torna
    indietro su un arco di parabola;
  - una tangenza con se stessa nella fascia e due rami a 2δ e a 10⁻⁶;
  - uno spigolo, un nodo ripetuto, un tratto fermo in mezzo: nessun incontro;
  - una semiretta che incontra la spline stessa.
- Le proprietà su dati generati in modo deterministico: ogni tratto è monotono;
  invertire la spline dà gli stessi incontri con i parametri riflessi; nessuna
  coppia di tratti non elencata si tocca (campionamento).
- Un limite di tempo per i tratti sovrapposti e i rami vicini, come in
  `spline_pairs_near_test.cpp`.

## Fatto quando

- `spline_self.hpp` dà tratti monotoni, incontri e percorrenze come sopra, con
  le prove accanto al codice.
- I test di unità passano, limite di tempo compreso.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
