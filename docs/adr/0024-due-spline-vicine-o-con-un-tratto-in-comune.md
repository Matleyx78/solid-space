# ADR 0024: Le intersezioni di due spline vicine o con un tratto in comune

- **Stato:** Accettato
- **Data:** 2026-12-06
- **Richiesta:** #466 — da Tecnigrafo: tappa 0.8.2, Matleyx78/tecnigrafo#1101
  (pull request Matleyx78/tecnigrafo#1169); blocca
  Matleyx78/tecnigrafo#1108
- **Esito:** 3 pezzo nostro
- **Tappa:** 0.4 ([scheda](../tappe/0.4-spline-e-curve-libere.md)), con il
  pacchetto PS18 aggiunto a tappa aperta (ADR 0007, punto 12)

## Richiesta

Tecnigrafo chiede che `intersect` di due spline con un tratto in comune termini
e dia i tratti comuni, come il contratto dice già. Oggi il calcolo non termina
per due spline identiche, invertite, con i nodi riparametrizzati, per due
cubiche identiche, per due chiuse uguali e per due spline dritte con un tratto
comune parziale; lo snap *Intersezione* si blocca. La richiesta è la
[#466](https://github.com/Matleyx78/solid-space/issues/466); blocca PT18 di
Tecnigrafo (`TRIM` ed `EXTEND` con la spline, Matleyx78/tecnigrafo#1108).

## Valutazione

- **Spetta a solid-space, con il contratto che c'è.** La risposta è già
  fissata dall'[ADR 0021](0021-intersezioni-e-tagli-con-ellissi-e-spline.md)
  (punto 5 e la tabella dei casi: «due spline con un tratto in comune → un
  `AnyOverlap`») e da `any_curve.hpp` (`intersect`, «Band»: una parte vicina
  che contiene un tratto in comune esatto dà un solo tratto, `whole` per due
  chiuse con gli stessi punti; fuori dalle parti vicine non c'è nulla). Non è
  una capacità nuova: è un difetto del codice unito con PS8
  ([#449](https://github.com/Matleyx78/solid-space/pull/449), commit
  `cf82567`). OCCT è escluso dal 2D dall'ADR 0030 di Tecnigrafo, punto 5
  (ADR 0007, punto 8): l'esito resta il 3 dell'ADR 0021.
- **Dove si blocca** (prova eseguita il 2026-12-06 su `main` `39f3711`, GCC 13
  Release, con un programma fuori dal repository e un limite di tempo per
  caso). I sei casi della #466 non rispondono in 20 s; una spline dritta con un
  segmento sovrapposto risponde in 0,1 ms. Il calcolo resta nel risolutore di
  due curve di PS4 (`solveCurvePair`, `geom2d/src/curve_pair.cpp`), chiamato
  da PS8 per due spline (`twoSplines` → `splineSpans` → `solvePaths`,
  `geom2d/src/spline_pairs.cpp`) con la soglia δ/2.
- **Perché.** La prova di vicinanza di PS4 usa il riquadro dei punti e la
  corda grassa: un pezzo sta entro (b − a)·|raggi della derivata|/2 dalla sua
  corda. Per riconoscere un tratto vicino questa distanza deve stare sotto la
  soglia, cioè sotto 2⁻⁴⁵·N, e cresce con il quadrato della larghezza della
  cella: le zone restano lunghe circa 2⁻²² della curva, e un tratto in comune
  ne chiede decine di milioni. Misurate circa 40 000 celle al secondo, con
  zone di 3·10⁻⁸ per due parabole identiche: ore di calcolo. Le spline dritte
  del caso parziale si bloccano lo stesso, perché la velocità non è costante
  e il raggio della derivata non è zero: l'intestazione di PS4 («along
  straight pieces one zone is enough») vale solo a velocità costante.
  **Controprova:** con la soglia di PS4 moltiplicata per 2²⁰ i sei casi
  finiscono in 1–11 s con il tratto comune giusto (`whole` per le chiuse, i
  parametri 0→2 e 1→0), quindi il resto di PS8 a valle funziona.
- **Lo stesso difetto per le spline vicine.** Due copie di una parabola
  traslate di d (con la risposta fissata: nessun punto) rispondono in un tempo
  che cresce come 1/√d: 7,6 ms con d = 10⁻², 82 ms con 10⁻⁴, 0,78 s con
  10⁻⁶, 6,5 s con 10⁻⁸; con 10⁻¹⁰, 10δ e 2δ nessuna risposta in 30 s. È la
  stessa causa del punto 2 del giro 4 della revisione di PS16
  ([#463](https://github.com/Matleyx78/solid-space/pull/463)), che col raggio
  zero passa proprio da qui.
- **Un secondo difetto della stessa coppia, con il prolungamento.** Due spline
  uguali prolungate (anche di grado 1, dove la velocità è costante e il
  calcolo è veloce) danno tre tratti comuni, la curva e le due semirette,
  invece di uno, che si toccano o si sovrappongono; e l'estremo di un tratto
  su una semiretta ha il parametro giusto (al limite del dominio) ma il punto
  (0, 0) invece del punto con una coordinata `kMaxCoordinate`. Con una spline
  e un segmento prolungati la risposta è giusta (un tratto, estremi a ±2⁵⁰).
  Anche questo il contratto lo fissa («Band», e `AnyOverlap`), ed `EXTEND`
  (PT18) prolunga le curve.
- **Perché la CI era verde.** I tratti in comune fra due spline di RS8a sono
  di grado 1 a velocità costante e senza prolungamento; i test di PS4 usano
  soglie di 10⁻⁶ e 10⁻⁹.
- **Non verificato:** un rimedio non è stato provato; i tempi sono di una
  sessione nel cloud, non del computer del responsabile.

## Alternative considerate

- **Esiti 1 e 2:** esclusi dall'ADR 0030 di Tecnigrafo, punto 5.
- **Esito 4:** il bisogno è un'operazione geometrica di `geom2d` (ADR 0008).
- **Correggere il risolutore di PS4 per tutti** (una prova di vicinanza e di
  separazione di ordine più alto in `curve_pair.*`, che PS8, PS15 e PS16
  userebbero): più generale, ma cambia un interno usato da tre pacchetti, due
  dei quali hanno una pull request aperta, e per le parallele di PS16 con
  raggio diverso da zero servirebbe comunque un adattatore suo. Scartata per
  ora dal responsabile; resta possibile se il banco (PS17) o PS15 mostrano lo
  stesso difetto.
- **Allargare la soglia o la fascia:** cambierebbe il contratto (le decisioni
  fuori dalla fascia sono garantite, ADR 0021, punto 11).

## Decisione

1. Il contratto non cambia: `any_curve.hpp`, commenti compresi, e l'ADR 0021
   restano come sono.
2. Un pacchetto nella tappa aperta, **PS18**, limitato al codice di PS8 per due
   spline (`geom2d/src/spline_pairs.cpp`, con un eventuale interno nuovo usato
   solo da lì), corregge i due difetti: `intersect` di due spline termina e
   risponde in tempi da snap quando le spline hanno un tratto in comune o
   corrono vicine, dentro o appena fuori dalla fascia; con il prolungamento un
   tratto comune connesso è un solo `AnyOverlap`, con gli estremi sulle
   semirette al limite del dominio. Il risolutore di PS4 non cambia, salvo il
   commento sul costo della prova di vicinanza.
3. I casi li scrive prima un pacchetto di riferimenti, **RS18**, di un agente
   diverso da chi realizza (ADR 0004): i sei casi della #466, le loro varianti
   scambiate, le spline prolungate, le parallele fuori dalla fascia e gli
   incroci a piccolo angolo.
4. PS18 passa prima degli altri pacchetti ancora da fare, perché blocca la
   tappa aperta di Tecnigrafo (ADR 0007, punto 12).

## Contratto

Nessuno: la valutazione non cambia interfacce pubbliche.

## Conseguenze

- Tocca solo `geom2d`, in file di PS8; nessuna dipendenza nuova.
- Le coppie di due spline senza tratti vicini restano quelle di oggi: i casi
  dell'archivio non cambiano, salvo, se serve, i bit degli estremi dei tratti
  in comune fra due spline, dentro le loro tolleranze.
- Il raggio zero di `fillet` (PS16) passa da `intersect` e si corregge con
  PS18; le parallele di PS16 con raggio diverso da zero restano a PS16.
- PS17 aspetta anche PS18.

## Verifica

- **Casi di riferimento** in `tests/corpus/casi/geom2d/`, scritti da RS18 con
  l'operazione `anyIntersect` di PS8 e valori attesi indipendenti dal
  programma (aritmetica esatta, `decimal` o `mpmath`), come dice la scheda di
  [PS18](../tappe/0.4/PS18-spline-vicine.md).
- **Test di unità di PS18** con un limite di tempo per ogni caso, così un
  ritorno del difetto fa fallire la CI invece di bloccarla.
- **Quando è soddisfatta** (dalla #466, criterio di chiusura della tappa): in
  Tecnigrafo un test che chiede le intersezioni di due spline identiche e di
  due spline con un tratto comune parziale termina nella CI sui tre sistemi e
  riceve il tratto comune, e lo snap *Intersezione* vicino a due spline
  sovrapposte risponde (PT18).
