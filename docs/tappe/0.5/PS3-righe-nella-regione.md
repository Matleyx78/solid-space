# [0.5-PS3] `geom2d`: `clipToRegion` con lati di ellissi e spline

- **Tappa:** 0.5 — [piano](../0.5-retini-con-lati-curvi.md)
- **Issue:** #519
- **Difficoltà:** media
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto: è in testa al percorso critico di
  Tecnigrafo (LAVORO-IN-PARALLELO.md, «Preparare il piano»). La revisione di Codex
  è mirata, in fascia forte, sui vertici con giunzione, sulle tangenze e sulle
  prestazioni
- **Impegno:** alto
- **Riferimenti:** issue `[0.5-RS3a]` (#517), agente codex, fascia forte;
  `[0.5-RS3b]` (#518), agente codex, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/any_region.hpp`
  (`clipToRegion`, `toAnyLoop`); usa `clipping.hpp` (`RegionClipping`)
- **Dipende da:** la revisione del contratto `[0.5-CS]` (#505, chiusa); PS1
  (#515); PS2 (#516); PS14 (#553); RS3a (#517), RS3b (#518)
- **Sblocca in Tecnigrafo:** le righe dei retini con lati curvi (`core`) della
  0.8.5, e dietro di loro il DXF e `-HATCH`: è il primo del percorso
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0026](../../adr/0026-regioni-con-lati-di-ellissi-e-spline.md)
  («I casi della richiesta»; Decisione, punti 3, 4, 8 e 9); `any_region.hpp`
  (`clipToRegion`); `clipping.hpp`; le schede [PS2](PS2-contorni-e-retta.md) e
  [PS14](PS14-tagli-e-classi.md) e le loro intestazioni, con `side_region.hpp`
  ([PS12](PS12-parita-lungo-una-retta.md));
  `geom2d/src/clipping.cpp` e `region_parts.hpp` (`RegionIndex`)

## File

- `geom2d/src/any_clipping.cpp` (nuovo: `clipToRegion` e `toAnyLoop`)
- `tests/geom2d/any_clipping_test.cpp` (nuovo)
- `tests/corpus/esegui/op_any_clipping.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.5-RS3a.txt` e `0.5-RS3b.txt`

Nessun `CMakeLists.txt`; `clipping.cpp` e `op_clipping.cpp` non si toccano.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `any_region.hpp`:

```cpp
[[nodiscard]] AnyLoop toAnyLoop(const Loop& loop);
[[nodiscard]] RegionClipping clipToRegion(std::span<const Segment> hosts, Extension hostExtension,
                                          std::span<const AnyLoop> region);
```

- **`toAnyLoop`**: la stessa alternativa con gli stessi `double`, senza
  controlli.
- **Senza `CurveLoop`**: la funzione di `clipping.hpp`, bit per bit.
- **Altrimenti**: i contorni di `loop_sides.hpp`, le parti di `line_parity.hpp`,
  poi il passo 3 di `clipping.hpp` (tratti massimi dentro e sul bordo, le due
  liste indipendenti) e gli estremi di `StretchEnd`: entro gli errori di
  `clipping.hpp`, ed entro `kRelativeNearestError` · max(N, |p|) su una spline o
  vicino a un estremo arrotondato, anche per il punto dato dalla stazione.
- **Gli scarti**: ospiti in `skippedHosts`, contorni in `skippedLoops`, con il
  loro indice; nessuna diagnosi della chiamata.
- **Ogni ospite da solo**: gli stessi bit da solo e con gli altri.

**Prestazioni** (ADR 0026, punto 9): 256 righe su dieci lati curvi in meno di
10 ms. Le righe di una famiglia sono parallele, quindi la distanza di un lato
da loro si prepara una volta. **Attenzione:** le righe che Tecnigrafo passa
hanno i due estremi arrotondati ciascuno per conto suo, quindi sono parallele
solo entro l'arrotondamento. Ciò che si prepara per la famiglia può solo
scartare lati o dare un intervallo di partenza allargato; il taglio e la classe
si calcolano sull'ospite vero, altrimenti cambiano quando è solo.

### Casi di verifica (per RS3a e RS3b)

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `anyClipToRegion` | `ospiti` (elenco di `segmento`), `prolunga_ospiti`, `regione` (elenco di contorni qualsiasi, forma di PS1); facoltativo `unisci_vuoti`: numero | `ospiti`, `ospiti_scartati`, `loop_scartati`, con le chiavi di `clipToRegion` ([PS5 della 0.3](../0.3/PS5-taglio.md)) |

Con `unisci_vuoti`, prima di scrivere `dentro` l'operazione unisce i tratti
separati da un vuoto non più lungo di quel numero e toglie quelli non più lunghi:
serve ai casi nella fascia, dove uno o due tratti sono tutti e due giusti. Un
caso senza quella chiave confronta i tratti come sono. L'operazione chiama
sempre anche ogni ospite da solo e fa fallire il caso se i bit cambiano; con
soli `cerchio` e polilinee confronta anche con `clipToRegion` della 0.3.

**RS3a** (fascia forte, dopo RS0; decisioni con `fractions`, punti con `decimal` o
`mpmath`) copre almeno, alle scale dell'ADR 0009:

- H1: la riga per il vertice (15; 30) a 120°, a 45° e lungo la corda; una riga
  per il vertice (175; 30) di H2, che nel retino ha un vuoto di 2,1e-14: un
  tratto o nessuno, mai uno aperto;
- la tangente a un'ellisse intera nei `double` dati, dalla parte interna (non
  spezza) ed esterna (nessun tratto), e a un `double` di distanza; la tangente a
  un arco d'ellisse lontano dai suoi estremi;
- la tangente a una spline, nella fascia (`unisci_vuoti`), e fuori dalla fascia
  dai due lati;
- i dati della #506: la riga (1, 0)–(9, 0) su un rettangolo con un lato spline a
  1e-11, senza e con l'ellisse lontana: fuori in tutti e due i casi;
- i dati della #507: due ellissi uguali (nessun tratto), un `CurveLoop` che
  percorre due volte la stessa ellisse (nessun tratto), tre ellissi uguali (un
  tratto);
- un `CurveLoop` che si incrocia; una giunzione lunga che chiude un pezzo solo;
  una riga lungo una giunzione fra dati e lungo un lato diritto (bordo, con il
  lato).

**RS3b** (fascia leggera), dopo RS0:

- H1–H4 di `autocad-retini-curvi`: alcune righe intere di `ANSI31`, `ANSI37`
  scala 0,8, `ANSI31` scala 1,5 a 15° e `NET`, con i contorni come li scrive il
  `HATCH`: tratti dentro e fuori dalle isole;
- contorni e ospiti non validi in mezzo a quelli buoni, di ogni tipo di pezzo,
  con indice e diagnosi; un `CurveLoop` vuoto o di soli punti
  (`degenerateCurve`); regione vuota;
- un ospite con gli estremi scambiati; un caso già obbligatorio di
  `clipToRegion` ripetuto con lo stesso risultato.

## Regole della tappa che valgono qui

- **Contratto:** `any_region.hpp` e `clipping.hpp` non cambiano, commenti
  compresi. Se qualcosa manca o non torna, fermati come dice AGENTS.md.
- **Le intestazioni di PS2, PS12 e PS14** e gli interni delle tappe chiuse si usano senza
  cambiarli.
- **Fascia:** nessun caso impone un esito libero (ADR 0013, punto 4).
- **Una riga lungo un tratto diritto di una spline:** l'intestazione sposta
  insieme le curve con un tratto in comune, ma non nomina l'ospite. Dai il bordo,
  come per un lato diritto: vale con tutte e due le letture. Nessun caso lo
  impone.
- **Determinismo** (ADR 0026, punto 10).
- File comuni: nessuno; cancelli solo i file dei tuoi riferimenti.

## Test richiesti

- `any_clipping_test.cpp`, su dati generati in modo deterministico: con soli
  contorni della 0.3 gli stessi bit; ogni ospite gli stessi bit da solo e in una
  famiglia di 256; la somma dei tratti di molte righe parallele, per il passo,
  approssima l'area della regione; permutare i contorni, invertirli o cambiare
  il primo pezzo non cambia le decisioni.
- Un **limite di tempo** sulla funzione pubblica, come in
  `spline_pairs_near_test.cpp`, distinto dall'obiettivo qui sotto: una famiglia di
  righe su una regione con due contorni di spline uguali, con due spline vicine (a
  2δ e a 10⁻⁶) e con due sovrapposte in parte; una riga lungo una spline dritta e
  una a 2δ da lei. Ogni chiamata termina, con tratti disgiunti e in ordine.
- Il tempo di 256 righe su dieci lati curvi, misurato in Release, va nella pull
  request accanto all'obiettivo; non fa fallire la CI.
- I casi di RS3a e RS3b passano.

## Fatto quando

- `toAnyLoop` e `clipToRegion` sono realizzate come dichiara `any_region.hpp`.
- I casi di `[0.5-RS3a]` e `[0.5-RS3b]` passano e i loro file sono cancellati da
  `in-attesa/`.
- Il job del determinismo e la CI sono verdi.

## Prova a secco dei riferimenti

La riga per il vertice di H1 a 120°, con i lati del retino `9B`:

```json
{ "versione": 1, "id": "righe-h1-per-il-vertice-a-120", "componente": "geom2d",
  "ingresso": { "operazione": "anyClipToRegion",
    "ospiti": [ { "segmento": { "inizio": [15, 30], "fine": [5, 47.32050807568877] } } ],
    "prolunga_ospiti": "extended",
    "regione": [ { "lati": [
      { "ellisse": { "centro": [40, 30], "asse_maggiore": [25, 0], "rapporto": 0.48,
                     "parametro_iniziale": 0, "parametro_finale": 3.141592653589792 } },
      { "segmento": { "inizio": [15, 30], "fine": [65, 30] } } ] } ] } }
```

- **Strumenti:** il contorno qualsiasi di PS1, in «Dipende da» dei due RS; il
  validatore di `main`. Il file lo registra RS0.
- **Dipendenze:** PS2, PS14.
- **Regole già scritte:** la fascia locale (#506), le percorrenze (#507),
  l'ellisse esatta (ADR 0026, punto 4), le classi (`clipping.hpp`, passo 2).
- **Risposte condivise:** nessuna. I casi di `clipToRegion` della 0.3 non
  cambiano, e Tecnigrafo continua a chiamare la funzione di oggi finché la 0.8.5
  non sposta il sottomodulo.
