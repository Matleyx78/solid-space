# [0.4-PS19] `geom2d`: `fillet` con la tangenza sul bordo di un pezzo

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #484
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** medio; impegno alto. La revisione di Codex è mirata,
  in fascia forte, sugli estremi stazionari e sulla lettura della tangenza
  all'estremo
- **Riferimenti:** issue `[0.4-RS19]` (#483), agente codex, fascia forte
- **Contratto:** `geom2d/include/solid_space/geom2d/any_tangency.hpp`
  (`fillet` per `AnyCurve`), che non cambia
- **Nasce da:** richiesta [#482](https://github.com/Matleyx78/solid-space/issues/482),
  [ADR 0025](../../adr/0025-raccordi-con-la-tangenza-sul-bordo.md); aggiunto a
  tappa aperta (sezione 8 del piano)
- **Dipende da:** PS4 (#373), PS16 (#408), RS19 (#483)
- **Sblocca in Tecnigrafo:** PT20 (Matleyx78/tecnigrafo#1116)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0025](../../adr/0025-raccordi-con-la-tangenza-sul-bordo.md)
  (la diagnosi e la controprova); `any_tangency.hpp`, da `AnyTangencyPoint`
  alla fine; la scheda di [PS16](PS16-raccordi.md); `geom2d/src/curve_pair.hpp`
  (PS4, «The ends of the domains» e «The unresolved cells, downstream»); in
  `geom2d/src/any_fillet.cpp`: `Piece`, `piecesOf`, `clipped`, `offsetPath`,
  `offsetPathsShareBand`, `findCandidates`, `turnsBack`

## File

- `geom2d/src/any_fillet.cpp` (di PS16)
- `tests/geom2d/any_fillet_ends_test.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS19.txt`

Nessun `CMakeLists.txt`. `any_tangency.hpp`, `curve_pair.*`, `any_pairs.*`,
`tests/geom2d/any_fillet_test.cpp` e `tests/corpus/esegui/op_any_fillet.cpp` non
si toccano. Se serve un altro file, dillo prima, con il motivo, e fermati.

## Cosa fare

Correggere, senza cambiare il contratto, il difetto dell'ADR 0025: `fillet` con
una spline o un'ellisse non risponde, o risponde dopo secondi, quando il centro
del raccordo cade sul bordo di un pezzo passato a PS4.

1. **Il tratto di retta cercato** (`clipped`): un margine oltre la proiezione
   dell'altro pezzo più r, così il centro non sta mai in fondo al tratto. I
   limiti di una semiretta della spline restano quelli veri.
2. **La fine di un pezzo di spline o di un quarto di ellisse o cerchio:** la
   curva data a PS4 è valutabile anche oltre il dominio di ricerca
   (`lowerLimit` e `upperLimit` più larghi), che resta quello di oggi. Nella
   controprova dell'ADR bastano gli stessi polinomi scritti su un intervallo
   più largo di 1/64 per parte.
3. **Gli estremi stazionari** (velocità nulla all'estremo della spline o di un
   suo pezzo): lì il polinomio torna indietro e il punto 2 non basta. Il metodo
   è dell'esecutore, per esempio decidere a parte il punto estremo del luogo,
   che ha una normale definita, prima di passare il resto a PS4.
4. **Dentro la fascia, l'estremo vince** (ADR 0025, punto 3): una tangenza entro
   δ da un estremo di una spline aperta si restituisce all'estremo, `atStart` o
   `atEnd`, con il parametro dell'estremo. Un raccordo che consuma esattamente
   la spline è `found`.

Il perché delle scelte sta nei commenti di `any_fillet.cpp`.

**Tempi:** sotto i 10 ms in Release sul computer della CI per i casi di RS19
con una linea, sotto i 50 ms con un cerchio o un'ellisse; i tempi misurati vanno
nella pull request.

**Vincoli.**

- **Contratto:** `any_tangency.hpp` non cambia, commenti compresi. Se qualcosa
  non torna, fermati come dice AGENTS.md.
- **Un incrocio appena oltre la fine di un pezzo** non è un candidato di quel
  pezzo, salvo entro δ: oltre la fine c'è il pezzo dopo, o la semiretta. Lo
  stesso incrocio trovato da due pezzi vicini è un candidato solo.
- **Spigoli:** a uno spigolo della spline non c'è tangenza (regola 3). Allargare
  un pezzo non deve creare candidati oltre lo spigolo.
- **Nessuna fascia si allarga;** le celle non risolte di PS4 si trattano come
  oggi.
- **I casi esistenti** non cambiano esito. Se cambiano i bit di centri o punti
  di tangenza, dentro le tolleranze, la pull request elenca quali casi.
- **Due curve di `curves.hpp`:** bit per bit come oggi.
- **Determinismo** (ADR 0022, punto 9): trigonometria solo con `robust`.
- File comuni: `any_fillet.cpp` è di PS16, già unito; nessun altro pacchetto
  aperto lo tocca.

### Casi di verifica (per RS19)

Il vocabolario è quello dell'operazione `anyFillet` della scheda di
[PS16](PS16-raccordi.md) («Casi di verifica»). Errori:
`kRelativeNearestError · max(N, |p|)`.

**Che cosa non si scrive.** Entro δ da un estremo la posizione è libera: nei
casi con la tangenza a un estremo si scrivono il punto, la parte tenuta, il
centro e l'arco, non `sulla_curva`. Il raccordo che consuma tutta la spline non
è un caso dell'archivio, perché anche l'esito è libero.

**RS19** (fascia forte; i centri sono esatti, gli altri candidati si escludono
con un calcolo a parte) copre almeno, con il raggio 10 salvo dove detto, il
segmento (0,0)–(0,20) scelto in (0,16) e i nodi agganciati da 0 a 1:

- **la tangenza a un estremo, con la spline che resta intera**, scelta in
  (15; −0,5): grado 2, (10,0), (15,0), (20,−2), e grado 3, (10,0), (13,0),
  (17,−1), (20,−3); tutte e due anche in verso opposto. Centro (10,10);
- **la tangenza a un nodo interno**, nodi `[0,0,0,1,2,2,2]`: la spline curva
  (0,−2), (5,0), (15,0), (20,−2), scelta in (15; −0,5), e quella dritta (0,0),
  (5,0), (15,0), (20,0), scelta in (15,0). Tangenza in (10,0), parametro 1,
  `inside`;
- **la spline dritta con la tangenza a metà:** grado 2, (0,0), (10,0), (20,0),
  e grado 3, (0,0), (6,0), (14,0), (20,0), scelte in (15,0), con i raggi 10 e
  5; la cubica anche in verso opposto;
- **la tangenza vicina a un estremo ma fuori dalla fascia:** la spline di grado
  1 della #482, (10,0), (0,0), scelta in (8,0), con il segmento (0,0)–(0,10)
  scelto in (0,8) e il raggio 9,9 (in `double`);
- **spline e cerchio:** la prima spline di grado 2 con il cerchio di centro
  (−6, 22) e raggio 10, scelto in (2; 16,5): centro (10,10), tangenza sul
  cerchio in (2,16);
- **spline ed ellisse toccata in un vertice:** la spline (20,−2), (10,2),
  (0,−2), scelta in (9,0), e l'ellisse intera di centro (23,10), semiasse
  (3,0) e rapporto 0,5, scelta in (20; 10,2): centro (10,10), tangenza
  sull'ellisse in (20,10);
- almeno un caso per gruppo anche con gli ingressi scambiati (`-scambiate`).

## Test richiesti

- `any_fillet_ends_test.cpp`, con un **limite di tempo** per ogni chiamata (un
  filo di guardia che fa fallire il test, come in `any_fillet_test.cpp`: 2 s in
  Release, 60 s in Debug, 300 s con ASan/UBSan):
  - tutti i raccordi della tabella della #482. Con il raggio 10, dove la spline
    è consumata tutta: `found`, centro (10,10), posizione all'estremo;
  - due spline che il raccordo consuma tutte e due: (10,0), (5,0), (0,−2) e
    (0,10), (0,5), (−2,0), raggio 10: `found`;
  - gli estremi stazionari: grado 3, (10,0), (10,0), (5,0), (0,−2) e la stessa
    in verso opposto, e quella dritta (10,0), (10,0), (0,0), (0,0), con i raggi
    10 e 5;
  - le stesse curve con i nodi da 1 a 2 e da −1 a 0, razionali (pesi 1, ½, 1),
    a scale 10⁻³ e 10⁴ e traslate di (10⁵, 5·10⁴);
  - il raggio 10 ± 10⁻⁶ sulla spline di grado 1 della #482: `found` sotto,
    `radiusTooLarge` sopra;
  - la spline di grado 1 con lo spigolo in (10,0), nodi `[0,0,1,2,2]`, punti
    (0,0), (10,0), (10,−10), scelta in (8,0), e il segmento (0,0)–(0,20): con i
    raggi 10,1 e 12 `none` (la tangenza sarebbe oltre lo spigolo), con 9
    `found`;
  - scambiare gli ingressi scambia i risultati.
- I casi di RS19, RS16a e RS16b e i test di PS16 passano.

## Fatto quando

- `fillet` risponde, entro il limite di tempo dei test e nei tempi detti sopra,
  per i casi di RS19 e i test richiesti, con i risultati che `any_tangency.hpp`
  fissa.
- Un raccordo che consuma esattamente una spline è `found`, con la posizione
  all'estremo.
- I casi di `[0.4-RS19]` passano e il suo file è cancellato da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

La prima spline: C(u) = (10 + 10u, −2u²), che parte da (10,0) con la tangente
verso +x. Il punto (0,16) ne mostra il lato sinistro, e (15; −0,5) mostra il
lato destro del segmento, percorso verso l'alto. Il luogo dei centri a sinistra
della spline ha x = 10 + 10u + 40u/√(100 + 16u²), che vale 10 solo per u = 0; la
semiretta iniziale dà y = 10 con x ≤ 10, cioè lo stesso punto; quella finale ha
x > 20. L'unico centro è (10,10), con le tangenze (10,0) e (0,10). L'arco corto
va da −π/2 con ampiezza −π/2, e le due curve tengono `toEnd`.

```json
{ "versione": 1, "id": "raccordo-qualsiasi-estremo-spline-intera", "componente": "geom2d",
  "ingresso": { "operazione": "anyFillet",
    "prima": { "spline": { "grado": 2, "nodi": [0, 0, 0, 1, 1, 1],
      "punti_di_controllo": [[10, 0], [15, 0], [20, -2]] } },
    "punto_prima": [15, -0.5],
    "seconda": { "segmento": { "inizio": [0, 0], "fine": [0, 20] } },
    "punto_seconda": [0, 16],
    "raggio": 10 } }
```

In `atteso`, `sulla_prima` ha solo `punto`; `sulla_seconda` ha anche la
posizione `inside`.

- **Strumenti:** la forma `curva qualsiasi` di PS1 e l'operazione `anyFillet` di
  PS16, su `main`; il validatore di `main`.
- **Dipendenze:** nessun pacchetto aperto: PS1 e PS16 sono uniti.
- **Fonte:** `any_tangency.hpp` e ADR 0022; la richiesta #482 e l'ADR 0025.
- **Regole già scritte:** le regole 3–5 di `fillet`; la fascia decisione per
  decisione (#352), con le posizioni libere entro δ da un estremo.
- **Risposte condivise:** nessuna. I casi di RS16a e RS16b non cambiano; il caso
  `fillet/curve-limiti` di Tecnigrafo (RT20) chiede `found` per la spline
  consumata, come il punto 3 dell'ADR 0025.
