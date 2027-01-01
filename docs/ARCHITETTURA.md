# Architettura in breve

La mappa per orientarsi nel codice. Le motivazioni sono negli ADR, elencati in
fondo.

## Componenti

```text
features -> kernel, naming, solver
kernel   -> robust, naming, geom2d (quando serve), OCCT (privato)
solver   -> robust, geom2d (quando serve), libslvs (privato)
geom2d   -> robust
naming   -> (nessuna dipendenza)
robust   -> (nessuna dipendenza)
```

Le dipendenze vanno in un solo verso: nessun componente conosce chi lo usa. Le
operazioni di `kernel` passano a `naming` la genealogia che emettono.

| Componente | Namespace | Contiene | Può usare |
|---|---|---|---|
| `robust` | `solid_space::robust` | tipi di base (`Point2`, `Result`), predicati esatti (2D, poi 3D), trigonometria e funzioni elementari deterministiche (`tan`, `acos`, `hypot`), politica delle tolleranze | solo libreria standard |
| `geom2d` | `solid_space::geom2d` | curve del piano (segmento, arco, cerchio, segmento di polilinea, polilinea), intersezioni e lato, tangenze e raccordi, curva parallela, regola delle tolleranze sulle curve; regioni: contorno e isole da un punto, contorni annidati, curve tagliate sulla regione; ellisse e arco d'ellisse (fuori da `Curve`); spline del DXF, lunghezze e aree, intersezioni e tagli, tangenti, parallele e raccordi di curve qualsiasi, spline per punti di passaggio e unione in una spline | `robust` |
| `naming` | `solid_space::naming` | `StableId`, grafo di genealogia, serializzazione | solo libreria standard |
| `solver` | `solid_space::solver` | interfaccia del solver, motore su libslvs, diagnosi dei conflitti | `robust`, `geom2d` (quando serve), libslvs (privato) |
| `kernel` | `solid_space::kernel` | forme opache, primitive, estrusione e rivoluzione, booleane, raccordi, controllo di validità, strategie di ripiego, STEP | `robust`, `naming`, `geom2d` (quando serve), OCCT (privato) |
| `features` | `solid_space::features` | grafo delle feature, rigenerazione, risoluzione dei riferimenti | `kernel`, `naming`, `solver` |

Ogni componente è un target CMake con alias `solid_space::<nome>` e si compila da
solo. Il CAD 2D di Tecnigrafo userà `robust`, `geom2d` e `solver`, senza OCCT: l'opzione
CMake `SOLID_SPACE_BUILD_KERNEL=OFF` spegne `kernel` e `features`.

## Regole che valgono ovunque

1. **Le interfacce pubbliche non mostrano dipendenze esterne.** Nessuna
   intestazione pubblica include OCCT, libslvs, Eigen o altro: le forme sono
   maniglie opache, le strutture interne stanno dietro il file `.cpp`.
2. **Nessun puntatore di memoria come riferimento.** Schizzi, vincoli e feature
   citano `StableId`, mai indirizzi né tipi del nucleo.
3. **Gli errori sono valori.** Nessuna eccezione attraversa l'interfaccia
   pubblica: le operazioni restituiscono un risultato con diagnosi (ADR 0003).
4. **Risultati deterministici.** Stessi ingressi, stessi identificativi e stessi
   risultati sui tre sistemi operativi (ADR 0004).
5. **Dipendenze verso il basso.** Un componente non può includere uno che sta
   sopra di lui nel grafo.
6. **Decisioni esatte, costruzioni con errore dichiarato.** In `robust` e
   `geom2d` ogni decisione è esatta sui `double` ricevuti, ogni costruzione
   dichiara il suo errore, e le tolleranze si applicano solo con le funzioni
   che le nominano. Il calcolo in virgola mobile sta nei `.cpp`, senza
   contrazione FMA e senza la trigonometria della libreria standard
   ([ADR 0008](adr/0008-componente-geom2d.md), punti 5 e 6).

## Naming topologico

Il componente `naming` non conosce OCCT. Le operazioni del `kernel` gli passano che
cosa è stato generato, modificato o cancellato (gli algoritmi di costruzione di
OCCT espongono queste informazioni), e `naming` ne ricava gli identificativi e
tiene il grafo di genealogia. La funzione degli identificativi e il formato di
salvataggio si fissano con l'ADR della tappa che porta il naming.

## Dove si trova cosa

```text
<componente>/CMakeLists.txt                    target e dipendenze
<componente>/include/solid_space/<componente>/ interfaccia pubblica
<componente>/src/                              implementazione (anche intestazioni private)
geom2d/src/exact/                              implementazioni interne esatte
geom2d/src/exact/polynomial.*                  polinomi esatti fino al quarto grado (0.3)
geom2d/src/local_order.*, winding.*            ordine intorno a un punto e parità (0.3)
geom2d/src/arrangement.*                       arrangiamento delle curve (0.3)
geom2d/src/region_parts.*                      parti di una curva in una regione (0.3)
geom2d/src/ellipse_meaning.*, ellipse_conic.hpp significato esatto dell’ellisse (0.3)
geom2d/src/spline_meaning.*                    significato della spline e valutazioni con errore garantito (0.4)
geom2d/src/bernstein.*                         operazioni e isolamento certificato delle radici in base di Bernstein (0.4)
geom2d/src/curve_pair.*                        risolutore certificato per coppie di curve parametriche (0.4)
geom2d/src/any_pairs.*                         interfacce e smistamento delle intersezioni fra curve qualsiasi (0.4)
geom2d/src/spline_feet.hpp                     candidati e classificazione dei piedi sulla spline (0.4)
geom2d/src/cubic_approximation.*               approssimazione certificata con spline cubiche (0.4)
tests/<componente>/                            test del componente
tests/corpus/                                  archivio dei casi di verifica (ADR 0004)
third_party/                                   OCCT e SolveSpace, sottomoduli fissati e non modificati
docs/                                          visione, architettura, roadmap, tappe, ADR
```

Ogni componente ha la sua cartella con `CMakeLists.txt` e `src/`; le intestazioni
pubbliche nascono con la tappa che le porta. `robust` e `geom2d` hanno realizzato
nelle tappe 0.2, 0.3 e 0.4 le intestazioni del contratto con Tecnigrafo
([ADR 0007](adr/0007-tappe-su-richiesta.md), punto 15).

## Dipendenze esterne

- **OCCT** si cerca prima come pacchetto di sistema (`find_package`); in
  mancanza si usa il sottomodulo `third_party/occt`, a una versione fissata. Lo
  collega solo `kernel`, in modo privato.
- **libslvs** viene dal sottomodulo `third_party/solvespace`, non modificato. Lo
  collega solo `solver`, in modo privato. Le correzioni vanno al progetto a monte
  o, se servono, in un ADR che spiega perché.
- Nessuna nuova dipendenza senza un ADR.

## Decisioni architetturali

| ADR | Titolo | Stato |
|---|---|---|
| [0000](adr/0000-modello.md) | Modello di ADR | Modello |
| [0001](adr/0001-scopo-e-confini.md) | Scopo e confini | Accettato |
| [0002](adr/0002-componenti-e-dipendenze.md) | Componenti e dipendenze | Accettato |
| [0003](adr/0003-convenzioni.md) | Convenzioni di linguaggio, errori e stile | Accettato |
| [0004](adr/0004-robustezza-e-verifica.md) | Robustezza e verifica | Accettato |
| [0005](adr/0005-formato-dei-casi-di-verifica.md) | Formato dei casi di verifica e strumenti di controllo | Accettato |
| [0006](adr/0006-build-ci-e-sottomoduli.md) | Build, CI e sottomoduli | Accettato |
| [0007](adr/0007-tappe-su-richiesta.md) | Le tappe nascono dalle richieste di Tecnigrafo | Accettato |
| [0008](adr/0008-componente-geom2d.md) | Il componente `geom2d` | Accettato |
| [0009](adr/0009-regola-delle-tolleranze-del-piano.md) | Una regola unica per coincidenze e tolleranze del piano (richiesta #23, esito 3) | Accettato |
| [0010](adr/0010-posizione-e-intersezioni-nel-piano.md) | Posizione reciproca e intersezioni di linee, archi e cerchi del piano (richiesta #20, esito 3) | Accettato |
| [0011](adr/0011-raccordi-e-tangenze-nel-piano.md) | Raccordi e tangenze tra linee, archi e cerchi del piano (richiesta #21, esito 3) | Accettato |
| [0012](adr/0012-curva-parallela-nel-piano.md) | Curva parallela di linee, archi, cerchi e polilinee del piano (richiesta #22, esito 3) | Accettato |
| [0013](adr/0013-esatto-dove-serve.md) | Esatto dove serve: decisioni esatte, costruzioni entro l'errore, dominio in basso e buchi visibili | Accettato |
| [0014](adr/0014-contorno-e-isole-di-una-regione.md) | Contorno chiuso e isole di una regione da un insieme di curve del piano (richiesta #214, esito 3) | Accettato |
| [0015](adr/0015-parti-di-una-curva-dentro-una-regione.md) | Parti di una curva dentro una regione del piano con le sue isole (richiesta #215, esito 3) | Accettato |
| [0016](adr/0016-tangente-arcocoseno-e-lunghezza-deterministici.md) | Tangente, arcocoseno e lunghezza di un vettore uguali su tutti i sistemi (richiesta #216, esito 3) | Accettato |
| [0017](adr/0017-ellisse-nel-piano.md) | Distanza, punto più vicino e intersezioni dell'ellisse e dell'arco d'ellisse (richiesta #217, esito 3) | Accettato |
| [0018](adr/0018-catena-degli-agenti.md) | Catena degli agenti avviata con un commento | Accettato |
| [0019](adr/0019-spline-nel-piano.md) | La spline del DXF come curva del piano (richiesta #325, esito 3) | Accettato |
| [0020](adr/0020-lunghezza-ellisse-e-spline.md) | Lunghezza d'arco, punto a una distanza e area di ellissi e spline (richiesta #327, esito 3) | Accettato |
| [0021](adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md) | Intersezioni e tagli con ellissi e spline (richiesta #324, esito 3) | Accettato |
| [0022](adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md) | Tangenti, perpendicolari, curve parallele e raccordi con ellissi e spline (richiesta #328, esito 3) | Accettato |
| [0023](adr/0023-spline-per-punti-di-passaggio.md) | La spline per punti di passaggio come AutoCAD, e le curve unite in una spline (richiesta #326, esito 3) | Accettato |
| [0024](adr/0024-due-spline-vicine-o-con-un-tratto-in-comune.md) | Le intersezioni di due spline vicine o con un tratto in comune (richiesta #466, esito 3) | Accettato |
| [0025](adr/0025-raccordi-con-la-tangenza-sul-bordo.md) | I raccordi con la tangenza sul bordo di un pezzo di curva (richiesta #482, esito 3) | Accettato |
| [0026](adr/0026-regioni-con-lati-di-ellissi-e-spline.md) | Regioni, contorni e righe dei retini con lati di ellissi e spline (richiesta #329, esito 3) | Accettato |
| [0027](adr/0027-macchina-della-catena.md) | La macchina della catena anche in solid-space (completa lo 0018) | Accettato |
| [0028](adr/0028-linee.md) | Una tappa aperta per linea (sostituisce in parte lo 0007, punto 12) | Accettato |
