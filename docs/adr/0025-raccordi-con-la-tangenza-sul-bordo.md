# ADR 0025: I raccordi con la tangenza sul bordo di un pezzo di curva

- **Stato:** Accettato
- **Data:** 2026-12-08
- **Richiesta:** #482 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1116,
  che è anche il pacchetto che blocca
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4 ([scheda](../tappe/0.4-spline-e-curve-libere.md)), con il
  pacchetto PS19 aggiunto a tappa aperta (ADR 0007, punto 12)

## Richiesta

Tecnigrafo chiede che `fillet` fra una spline e una linea risponda in tempi da
comando interattivo. Oggi, per dati ordinari, non risponde entro un minuto o
risponde dopo molti secondi: quando il punto di tangenza cade su un estremo
della spline, o vicino, e quando la spline è dritta di grado 2 o 3, anche con la
tangenza a metà. La richiesta, con la tabella dei tempi, è la
[#482](https://github.com/Matleyx78/solid-space/issues/482); blocca PT20 di
Tecnigrafo (`FILLET` con ellissi e spline, Matleyx78/tecnigrafo#1116).

## Valutazione

- **Spetta a solid-space, con il contratto che c'è.** Gli esiti sono già
  fissati da `any_tangency.hpp` e
  dall'[ADR 0022](0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md),
  il cui punto 10 chiede «un raccordo in qualche millisecondo». È un difetto
  del codice unito con PS16
  ([#463](https://github.com/Matleyx78/solid-space/pull/463), commit
  `5b91c92`). OCCT è escluso dal 2D dall'ADR 0030 di Tecnigrafo, punto 5
  (ADR 0007, punto 8): l'esito resta il 3 dell'ADR 0022.
- **Dove si blocca** (prove del 2026-12-08 su `main` `4ed0575`, GCC 13, `-O2`,
  con programmi fuori dal repository). `findCandidates`
  (`geom2d/src/any_fillet.cpp`) cerca i centri come punti comuni dei due luoghi
  a distanza r dalle curve, un pezzo alla volta, e passa le celle isolate al
  risolutore di PS4. Le pile campionate stanno tutte lì, in `solvePaths`.
- **Perché.** PS4 certifica un incrocio che cade sul bordo del dominio di
  ricerca solo se la curva è valutabile anche oltre (`curve_pair.hpp`, «The ends
  of the domains»: `lowerLimit` e `upperLimit` più larghi del dominio).
  `offsetPath` dà invece limiti uguali al dominio. Un centro sul bordo non si
  può certificare, e PS4 divide le celle attorno a lui fino a dove arrivano i
  `double`. Il centro cade sul bordo in tre modi:
  1. **il tratto di retta cercato.** `clipped` taglia la retta alla proiezione
     dell'altro pezzo più r, senza margine. Se la spline è dritta e
     perpendicolare alla linea, il centro sta esattamente in fondo a quel
     tratto, dovunque cada la tangenza sulla spline: per questo le spline dritte
     sono lente anche con la tangenza a metà;
  2. **la fine di un pezzo di spline**, cioè un estremo della spline o un nodo
     interno;
  3. **la fine di un quarto di ellisse o di cerchio**, cioè un vertice
     dell'ellisse.
- **Perché conta il verso.** Vicino al parametro 0 i `double` sono molto più
  fitti che vicino a 1. Con i nodi da 0 a 1 la tangenza all'inizio della spline
  non risponde in 60 s, quella alla fine risponde in secondi. La stessa spline
  con i nodi da 1 a 2 e la tangenza all'inizio risponde in 0,5 s.
- **Il difetto è più largo della tabella della #482.** Tempi su `main`, tutti
  con un esito fissato dal contratto:

  | Situazione | Tempo |
  |---|---|
  | spline di grado 2 o 3 che parte dal punto di tangenza e resta intera | oltre 60 s |
  | la stessa in verso opposto | 1,9 s (grado 2), 4,6 s (grado 3) |
  | tangenza a un nodo interno, spline curva o dritta di grado 2 | 2,0 s e 5,0 s |
  | spline e cerchio, tangenza all'inizio della spline, che resta intera | oltre 20 s |
  | spline ed ellisse toccata in un vertice, tangenza a metà della spline | oltre 20 s |

- **Controprova.** In una copia fuori dal repository: margine di un ottavo di r
  sul tratto di retta; pezzi di spline ed ellisse valutabili per 1/64 oltre
  ciascun estremo (gli stessi polinomi su un intervallo più largo); limiti di
  PS4 sull'intervallo allargato. I casi della #482 e quelli della tabella qui
  sopra rispondono in 0,3–20 ms, con lo stesso centro. Con il
  rimedio di prova passano i 32 test `AnyFillet` e i 49 casi `anyFillet`
  dell'archivio (Release, Linux).
- **Che cosa la controprova non risolve.**
  - Un estremo **stazionario** (i primi o gli ultimi punti di controllo uguali,
    velocità nulla) con la tangenza lì: oltre 20 s anche con il rimedio. Il
    polinomio oltre l'estremo torna indietro, quindi allargare l'intervallo non
    basta.
  - Il raccordo che **consuma tutta la spline** (la tangenza cade
    esattamente sull'estremo che dovrebbe restare, come nella colonna «Raggio
    10» della #482): dopo il rimedio l'arrotondamento può mettere la tangenza
    appena oltre l'estremo, e l'esito diventa `radiusTooLarge` (visto con due
    spline). Il contratto lo lascia libero entro δ dall'estremo, ma per chi usa
    `FILLET` la risposta utile è il raccordo, quella che due segmenti danno già
    con `tangency.hpp`.
- **Perché la CI era verde.** I casi di RS16a e RS16b e i test di PS16 hanno la
  tangenza lontana da estremi, nodi e vertici, o su una semiretta, che con una
  linea si risolve senza PS4.
- **Non verificato:** i tempi sono di una sessione nel cloud, non del computer
  del responsabile; la parallela di PS15 (`free_offset_pair.cpp`) usa limiti
  uguali al dominio e non è stata provata.

## Alternative considerate

- **Esiti 1 e 2:** esclusi dall'ADR 0030 di Tecnigrafo, punto 5.
- **Esito 4:** il bisogno è un'operazione geometrica di `geom2d` (ADR 0008).
- **Cambiare PS4** perché finisca prima sul bordo del dominio: lo usano anche
  PS8, PS15 e PS18, e la sua intestazione dice già che cosa deve dare chi lo
  chiama. Il difetto è di chi non lo fa.
- **Riconoscere solo le spline dritte** e trattarle come segmenti: risolve il
  caso di Tecnigrafo che si è bloccato, non le spline curve né le ellissi.
- **Allargare la fascia:** non serve, e cambierebbe il contratto.

## Decisione

1. Il contratto non cambia: `any_tangency.hpp`, commenti compresi, e l'ADR 0022
   restano come sono.
2. Un pacchetto nella tappa aperta, **PS19**, limitato a
   `geom2d/src/any_fillet.cpp` e ai suoi test: `fillet` risponde in qualche
   millisecondo anche quando il centro cade sul bordo di un pezzo, per tutti e
   tre i modi sopra e per gli estremi stazionari. Il risolutore di PS4 non
   cambia.
3. **Dentro la fascia, l'estremo vince.** Quando la tangenza cade entro δ da un
   estremo di una spline aperta, `fillet` la legge all'estremo (`atStart` o
   `atEnd`): un raccordo che consuma esattamente la spline è `found`, non
   `radiusTooLarge`. È una scelta fra quelle che il contratto lascia libere:
   la fissano i test di PS19, non l'archivio dei casi.
4. I casi li scrive prima un pacchetto di riferimenti, **RS19**, di un agente
   diverso da chi realizza (ADR 0004).
5. PS19 passa prima degli altri pacchetti ancora da fare, perché blocca la
   tappa aperta di Tecnigrafo (ADR 0007, punto 12).

## Contratto

Nessuno: la valutazione non cambia interfacce pubbliche.

## Conseguenze

- Tocca solo `geom2d`, in un file di PS16; nessuna dipendenza nuova.
- I casi esistenti non cambiano esito; possono cambiare i bit di centri e punti
  di tangenza, dentro le loro tolleranze.
- PS17 aspetta anche PS19, perché misura i raccordi.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti da RS19 con
  l'operazione `anyFillet` di PS16 e valori attesi indipendenti dal programma,
  come dice la scheda di [PS19](../tappe/0.4/PS19-raccordi-sul-bordo.md).
- **Test di unità di PS19** con un limite di tempo per ogni chiamata, così un
  ritorno del difetto fa fallire la CI invece di bloccarla.
- **Quando è soddisfatta** (dalla #482, criterio di chiusura della tappa): il
  caso `fillet/curve-limiti` di Tecnigrafo passa nella CI sui tre sistemi, e un
  test di Tecnigrafo che chiede i raccordi della tabella della #482 riceve per
  tutti una risposta senza attese avvertibili (PT20).
