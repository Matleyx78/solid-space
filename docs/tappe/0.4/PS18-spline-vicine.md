# [0.4-PS18] `geom2d`: due spline con un tratto in comune o vicine in `intersect`

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #470
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** issue `[0.4-RS18]` (#469), agente codex, fascia forte
- **Contratto:** `geom2d/include/solid_space/geom2d/any_curve.hpp`
  (`intersect`), che non cambia
- **Nasce da:** richiesta [#466](https://github.com/Matleyx78/solid-space/issues/466),
  [ADR 0024](../../adr/0024-due-spline-vicine-o-con-un-tratto-in-comune.md);
  aggiunto a tappa aperta (sezione 8 del piano)
- **Dipende da:** PS4 (#373), PS8 (#385), RS18 (#469)
- **Sblocca in Tecnigrafo:** PT18 (Matleyx78/tecnigrafo#1108); con PS16, il
  raggio zero di `FILLET` in PT20 (Matleyx78/tecnigrafo#1116)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0024](../../adr/0024-due-spline-vicine-o-con-un-tratto-in-comune.md)
  (la diagnosi, con i tempi misurati); [ADR 0021](../../adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md)
  (Decisione, punti 5, 7, 9, 10 e 11); `any_curve.hpp` fino a `intersect`;
  la scheda di [PS8](PS8-intersezioni.md) e il commento in testa a
  `geom2d/src/spline_pairs.cpp` («Two splines», «Shared stretches», «The
  rays»); `geom2d/src/curve_pair.hpp` (PS4, «The near test», «The end»);
  `geom2d/src/spline_meaning.hpp` (PS2) e `bernstein.hpp` (PS3)

## File

- `geom2d/src/spline_pairs.cpp` (di PS8: la coppia di due spline e le loro
  semirette)
- facoltativi, se il pacchetto lo chiede: `geom2d/src/spline_pairs_near.hpp` e
  `geom2d/src/spline_pairs_near.cpp` (nuovi, interni, usati solo da
  `spline_pairs.cpp`)
- `geom2d/src/curve_pair.hpp`: **solo il commento** «The near test», che dice
  che basta una zona lungo i pezzi dritti: vale solo a velocità costante, e il
  costo cresce come 1/√soglia lungo un tratto curvo o a velocità variabile.
  Nessun cambiamento di codice in `curve_pair.*`
- `tests/geom2d/spline_pairs_near_test.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS18.txt`

Nessun `CMakeLists.txt`. `any_curve.hpp`, `any_pairs.*`, `any_curve.cpp`,
`tests/corpus/esegui/op_any_intersect.cpp` e i test di PS8 non si toccano. Se
serve un altro file (per esempio il codice di `curve_pair.cpp`), dillo prima,
con il motivo, e fermati.

## Cosa fare

Correggere, senza cambiare il contratto, i due difetti dell'ADR 0024 nella
coppia di due spline di `intersect`:

1. **Spline con un tratto in comune o vicine.** Oggi la coppia passa al
   risolutore di PS4 con la soglia δ/2, e la sua prova di vicinanza, fatta con
   le corde, divide un tratto in comune o due spline che corrono a distanza d
   in un numero di celle che cresce come √(N / max(d, soglia)): ore per un
   tratto in comune, nessuna risposta in 30 s per due parallele a 2δ, 0,8 s a
   10⁻⁶. Dopo la correzione `intersect` di due spline risponde, per ogni caso
   di RS18 e dei test sotto, in **pochi millisecondi** in Release (obiettivo:
   sotto i 10 ms sul computer della CI per i casi di RS18; i tempi misurati
   vanno nella pull request):
   - con un tratto in comune esatto: un `AnyOverlap` per parte vicina, con gli
     estremi nella parte vicina e le posizioni sulle due curve, `whole` per due
     chiuse con gli stessi punti (`any_curve.hpp`, «Band»);
   - con le spline separate da più di δ: nessun punto, e niente tratti (fuori
     dalle parti vicine non c'è nulla);
   - con un incrocio a piccolo angolo (le spline restano entro δ solo vicino
     all'incrocio): il punto `crossing`, fissato dal contratto, senza il
     rallentamento visto in PS16 (punto 1 del giro 4 della #463);
   - dentro la fascia (spline più vicine di δ senza tratto in comune): un
     risultato libero, ma in tempi da snap.
2. **Il prolungamento.** Con `Extension::extended` un tratto comune connesso
   fra le due spline, sulla curva e sulle semirette, è **un solo** `AnyOverlap`:
   oggi due spline uguali prolungate danno tre tratti che si toccano o si
   sovrappongono, e l'estremo su una semiretta ha il punto (0, 0) invece del
   primo punto con una coordinata di modulo `robust::kMaxCoordinate`
   (`any_curve.hpp`, `AnyOverlap`; il caso spline e segmento prolungati già lo
   fa).

**Come.** La scelta è dell'esecutore, con il perché nel commento in testa a
`spline_pairs.cpp`. Due strade, senza imporne una:

- l'equazione implicita di un arco di nodi dell'altra spline (l'ADR 0021,
  «Valutazione», prevede già polinomi fino al grado 100 per due spline), con
  il meccanismo che `spline_pairs.cpp` usa oggi per una spline con una retta o
  una conica: il tratto in comune si decide in modo esatto (il polinomio è
  nullo sull'arco) e la separazione con la soglia del gradiente;
- una prova di vicinanza e di separazione degli archi di Bézier che conservi la
  correlazione fra due archi quasi uguali (differenze dei coefficienti prima
  di valutare), prima di passare a PS4 solo ciò che resta.

**Vincoli.**

- **Contratto:** `any_curve.hpp` non cambia, commenti compresi. Se qualcosa
  non torna, fermati come dice AGENTS.md.
- **Esatto dove lo era, fascia dove c'è:** nessuna fascia si allarga; le celle
  non risolte di PS4 si trattano come oggi (scheda di [PS4](PS4-due-curve.md),
  «le celle non risolte, a valle»).
- **Le coppie senza tratti vicini** restano quelle di oggi: nessun caso
  dell'archivio cambia esito; se cambiano i bit degli estremi di un tratto in
  comune fra due spline (dentro la loro tolleranza), la pull request elenca
  quali casi.
- **Simmetria** (#342): scambiare gli ingressi dà gli stessi bit, come oggi.
- **Determinismo** (ADR 0021, punto 9): le operazioni ammesse dal commento in
  testa a `spline_pairs.cpp`; nessuna trigonometria nuova.
- **Gli interni** di PS2, PS3, PS4 e delle tappe 0.2 e 0.3 si usano senza
  cambiarli (per `curve_pair.hpp` solo il commento detto sopra).
- File comuni: `spline_pairs.cpp` è di PS8, già unito; nessun altro pacchetto
  aperto lo tocca.

### Casi di verifica (per RS18)

Il vocabolario è quello dell'operazione `anyIntersect` della scheda di
[PS8](PS8-intersezioni.md) («Casi di verifica»): curve nella forma di PS1 sotto
`prima` e `seconda`, `prolunga_prima` e `prolunga_seconda`, e in `atteso`
`punti`, `sovrapposizioni` (`intera`, `da`, `a`, con `punto`, `sulla_prima`,
`sulla_seconda`) e `omessi_fuori_dominio`. L'operazione prova già lo scambio
degli ingressi. Errori: `kRelativeNearestError · max(N, |p|)`; gli estremi dei
tratti in comune con la tolleranza della parte vicina, come nei casi di RS8a
(`intersezione-spline-due-con-tratto-in-comune`).

**RS18** (fascia forte; valori con aritmetica esatta, `decimal` a molte cifre
o `mpmath` se c'è) copre almeno, senza prolungamento salvo dove detto:

- i sei casi della #466:
  - due spline identiche: grado 2, nodi `[0,0,0,1,1,1]`, punti di controllo
    (0,0), (5,10), (10,0);
  - la stessa e la sua copia con i punti di controllo in ordine inverso;
  - la stessa e la sua copia con i nodi `[0,0,0,2,2,2]`;
  - due cubiche identiche, nodi `[0,0,0,0,1,1,1,1]`, punti di controllo
    (0,0), (3,8), (7,8), (10,0);
  - due chiuse identiche di grado 2, nodi `[0,0,0,1,1,2,2,3,3,4,4,4]`, punti
    di controllo (1,0), (1,1), (0,1), (−1,1), (−1,0), (−1,−1), (0,−1),
    (1,−1), (1,0): senza pesi, e con i pesi del cerchio
    `[1, √½, 1, √½, 1, √½, 1, √½, 1]` (√½ in `double`): `intera`;
  - due spline dritte con un tratto comune parziale: (0,0), (5,0), (10,0) e
    (2,0), (6,0), (20,0), nodi `[0,0,0,1,1,1]` (la seconda a velocità non
    costante: il tratto va da (2,0) a (10,0));
- due spline diverse con un tratto in comune curvo: una parabola e un suo
  pezzo interno con nodi propri; una parabola e la sua elevazione al grado 3;
- i casi della #466 con le spline invertite e il tratto parziale anche con gli
  ingressi scambiati (`-scambiate`);
- con `extended` per tutte e due: due spline identiche aperte (un solo tratto,
  dagli estremi del dominio sulle semirette) e il tratto parziale fra due
  spline dritte (un solo tratto lungo tutta la retta, fino al dominio);
- due parabole separate: la prima e la sua copia traslata di d in y, con d
  scelto perché la distanza minima stia appena oltre δ (circa 3δ), a 10δ, a
  10⁻¹⁰ e a 10⁻⁶: nessun punto e nessun tratto;
- la prima e una sua copia che la incrocia con un angolo di circa 10⁻³ e
  10⁻⁵ rad (dati in `double`, il punto calcolato dai dati arrotondati): un
  incrocio.

## Test richiesti

- `spline_pairs_near_test.cpp`, con un **limite di tempo** per ogni chiamata
  (un filo di guardia che fa fallire il test, come in PS16: 2 s in Release, 60
  s in Debug e con ASan/UBSan), così un ritorno del difetto fa fallire la CI
  invece di bloccarla:
  - i casi di RS18, anche a scale diverse (10⁻³, 1, 10⁴) e traslati lontano
    dall'origine;
  - due spline con un tratto in comune di più archi di nodi, con nodi inseriti
    in una sola delle due, e razionali con pesi diversi sulla stessa curva;
  - due spline a distanza δ/4, δ/2, 2δ, 10δ, 10⁻⁸: risposta entro il limite,
    nessun punto oltre δ;
  - gli incroci a piccolo angolo a 10⁻³, 10⁻⁴ e 10⁻⁵ rad: un incrocio;
  - il prolungamento: le semirette di due spline uguali, e una semiretta sulla
    retta di un tratto dritto dell'altra.
- I casi di RS18, e quelli di RS8a e RS8b, passano.

## Fatto quando

- `intersect` di due spline risponde, entro il limite di tempo dei test e in
  pochi millisecondi in Release, per i casi di RS18 e i test sopra, con i
  risultati che `any_curve.hpp` fissa.
- Con il prolungamento un tratto comune connesso è un solo `AnyOverlap`, con gli
  estremi al limite del dominio.
- I casi di `[0.4-RS18]` passano e il suo file è cancellato da `in-attesa/`.
- Il commento di `curve_pair.hpp` sul costo della prova di vicinanza è
  corretto.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

Il caso parziale della #466: δ = `kRelativeSplineBand` · N = 2⁻⁴⁴ · 20. La
seconda è x(s) = 2 + 8s + 10s²: il tratto comune va da (2,0), con u = 1/5 sulla
prima e s = 0 sulla seconda, a (10,0), con u = 1 e s = (√384 − 8)/20.

```json
{ "versione": 1, "id": "intersezione-spline-due-dritte-tratto-parziale", "componente": "geom2d",
  "ingresso": { "operazione": "anyIntersect",
    "prima": { "spline": { "grado": 2, "nodi": [0, 0, 0, 1, 1, 1],
      "punti_di_controllo": [[0, 0], [5, 0], [10, 0]] } },
    "prolunga_prima": "none",
    "seconda": { "spline": { "grado": 2, "nodi": [0, 0, 0, 1, 1, 1],
      "punti_di_controllo": [[2, 0], [6, 0], [20, 0]] } },
    "prolunga_seconda": "none" } }
```

Negli altri casi: le spline identiche, invertite, riparametrizzate, cubiche e
chiuse della #466; le parallele e gli incroci a piccolo angolo, con il punto
calcolato a parte.

- **Strumenti:** la forma `curva qualsiasi` di PS1 e l'operazione
  `anyIntersect` di PS8, su `main`; il validatore di `main`.
- **Dipendenze:** nessun pacchetto aperto: PS1 e PS8 sono uniti.
- **Fonte:** `any_curve.hpp` e ADR 0021; la richiesta #466 e l'ADR 0024.
- **Regole già scritte:** la fascia di `intersect` (#342 simmetrica, #344
  passaggi); `kRelativeNearestError`; i limiti del dominio di un tratto in
  comune (`AnyOverlap`).
- **Risposte condivise:** nessuna. I casi di RS8a con due spline in comune
  (grado 1) non cambiano; le prove in Tecnigrafo (PT18) nascono dopo, con il
  sottomodulo a questo pacchetto.
