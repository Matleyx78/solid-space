# [0.4-PS12] `geom2d`: `joinToSpline` e `toPolyline`

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #397
- **Difficoltà:** media
- **Agente:** codex
- **Modello e impegno:** medio; impegno alto. La revisione di Claude è mirata,
  in fascia forte, sugli archi divisi in quarti di giro e sulle spline
  invertite
- **Riferimenti:** issue `[0.4-RS12a]` (#395), agente claude, fascia forte;
  `[0.4-RS12b]` (#396), agente claude, fascia leggera
- **Contratto:** `geom2d/include/solid_space/geom2d/spline_fit.hpp`
  (`JoinedCurve`, `ChainPiece`, `joinToSpline`, `toPolyline`)
- **Dipende da:** la revisione del contratto `[0.4-CS]` (#333, chiusa); PS3
  (#372), PS6 (#379), PS7 (#382), PS10 (#391); RS12a (#395), RS12b (#396)
- **Sblocca in Tecnigrafo:** con PS11, PT21 (`JOIN` con una spline come
  sorgente); con PS5, PS7 e PS10, PT15 (*Join* e *Polyline* di `SPLINEDIT`)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0023](../../adr/0023-spline-per-punti-di-passaggio.md)
  (Valutazione, «unione» e «polilinea»; Decisione, punti 6–8);
  `spline_fit.hpp`, da `JoinedCurve` alla fine; `spline.hpp` (`elevateDegree`,
  `bounds`); `curves.hpp` (`Polyline`); `geom2d/src/spline_meaning.hpp` (PS2) e
  `bernstein.hpp` (PS3); la scheda sorella [PS5](PS5-spline-per-passaggi.md)
  (lo stesso `spline_fit.hpp`, in un file suo)

## File

- `geom2d/src/spline_join.cpp`, `geom2d/src/spline_polyline.cpp` (nuovi)
- `tests/geom2d/spline_join_test.cpp`, `tests/geom2d/spline_polyline_test.cpp`
  (nuovi)
- `tests/corpus/esegui/op_spline_join.cpp` (nuovo)
- `tests/corpus/in-attesa/`: cancellare `0.4-RS12a.txt` e `0.4-RS12b.txt`

Nessun `CMakeLists.txt`; `spline_fit.cpp` di PS5 non si tocca.

## Cosa fare

Realizzare, senza cambiarle, queste dichiarazioni di `spline_fit.hpp`:

```cpp
using JoinedCurve = std::variant<Segment, Arc, PolylineSegment, Ellipse, Spline>;
struct ChainPiece { JoinedCurve curve; bool reversed = false; };
[[nodiscard]] Result<Spline> joinToSpline(std::span<const ChainPiece> pieces);
[[nodiscard]] Result<Polyline> toPolyline(const Spline& spline, int precision);
```

- **`joinToSpline`** come AutoCAD (ADR 0023, punto 6, e l'intestazione): grado
  il più alto, almeno 3, con `elevateDegree` (PS10) per le spline di grado più
  basso; razionale appena entra una curva che non è una spline o una spline
  razionale; una linea in un intervallo di parametro 1; archi e archi
  d'ellisse nel minimo numero di tratti uguali di al più un quarto di giro,
  con la fascia di #361 (k o k + 1 tratti vicino a k quarti di giro, mai
  k + 2), ciascuno l'arco razionale quadratico alzato al terzo grado; una
  spline presa prima nella sua forma agganciata all'intervallo utile, senza
  nodi esterni né controlli inutilizzati, con i nodi interni e le loro
  molteplicità (#475), e poi con i suoi nodi spostati (specchiati rispetto
  agli estremi utili, `u` in `u_p + u_n - u`, se invertita); il primo pezzo,
  se è una spline, comincia dal suo `u_p`; elevazione e pesi sono quelli della
  forma agganciata; giunzioni con il
  nodo ripetuto grado volte e un punto di controllo comune; i pesi di ogni
  pezzo riscalati da un fattore positivo suo, perché il peso iniziale sia 1
  nel primo pezzo e il peso finale del precedente negli altri, linee e spline
  non razionali comprese (#468); aperta, senza dati
  di passaggio. Le curve chiuse si rifiutano (#359); i nodi oltre il dominio
  come dice l'intestazione (#360). Una catena che si chiude dà una spline con
  gli estremi uguali, che `isClosed` dice chiusa: «aperta» riguarda solo come
  Tecnigrafo la scrive nel DXF (decisione del 2026-12-02, commento
  dell'intestazione).
- **`toPolyline`**: i vertici sulla curva, prima gli estremi dell'intervallo
  utile e i nodi distinti, poi la metà dei parametri di ogni intervallo il cui
  tratto sta più lontano della tolleranza 0,004 · D · 10^(−precisione / 21)
  dalla corda (D la diagonale di `bounds`, PS6), un intervallo alla volta
  (#362); la distanza di un tratto dalla corda con le radici di PS3, con la
  fascia dell'intestazione; bulge tutti 0; una chiusa dà una polilinea chiusa.

### Casi di verifica (per RS12a e RS12b)

| Dato | Forma in `ingresso` |
|---|---|
| catena | una lista di curve da unire (forma di PS1), sotto la chiave `pezzi` |
| spline e precisione | `spline` (forma di PS1), `precisione` (un intero) |

| Operazione | `ingresso` | `atteso` |
|---|---|---|
| `joinToSpline` | `pezzi` | `spline` (forma di PS1) e, facoltativo, `chiusa` (booleano: `isClosed` del risultato), oppure `diagnosi` (`dato` i del pezzo, o 0) |
| `toPolyline` | `spline`, `precisione` | `chiusa`, `primo_vertice`, `ultimo_vertice` e le proprietà `vertici_sulla_curva` e `entro_tolleranza`, con `numero_vertici` (intero esatto) solo dove la fascia non lo tocca; oppure `diagnosi` (`dato` 0 o 1) |

Le proprietà di `toPolyline`: `vertici_sulla_curva` vero vuol dire che ogni
vertice sta entro l'errore dalla curva (`nearest`, PS7);
`entro_tolleranza` vero vuol dire che i punti di `pointAt` su una griglia fitta
di ogni intervallo stanno entro la tolleranza dalla polilinea (con un margine
di 1e-9 relativo). Tolleranze di `joinToSpline`: punti di controllo
`kRelativeFitError · M`, i nodi delle linee esatti, gli altri con lo stesso
errore relativo, i pesi con `kRelativeFitError` relativo (#468), gli estremi
dei pezzi bit per bit.

**RS12a** (fascia forte; archi razionali e nodi con `decimal`) copre almeno:

- dai file di AutoCAD (RS0), con grado, pesi, nodi e punti di controllo del
  file come verità: J2, J3 e J4 di `autocad-curve-modifica`; J4 e J5 di
  `autocad-curve-modifica-2`; F3 di `autocad-splinedit`; le curve di partenza
  dalle ricette di `autocad-curve-modifica` e `autocad-curve-modifica-2` (le
  sequenze di `JOIN` e di *Join* di `SPLINEDIT`), con la chiave della ricetta
  nella `provenienza`;
- archi e archi d'ellisse con ampiezze lontane dai quarti di giro più di
  `kRelativeFitError` (180° è nella fascia, come ogni multiplo esatto: nessun
  caso impone il numero dei tratti lì, #361); 213° in 3 tratti;
- una catena che si chiude (tre segmenti a triangolo): la spline unita, con
  `isClosed` vero (l'operazione lo controlla anche, con la chiave `chiusa`);
- una spline invertita (nodi specchiati); una spline di grado 2 con una linea
  (grado 3); una razionale con una linea; due spline non razionali (risultato
  non razionale);
- le diagnosi: un cerchio intero come `Arc`, un'ellisse intera, una spline
  chiusa (`invalidValue` sul pezzo, #359); la catena vuota; un pezzo non
  valido di ogni tipo (dato i).

**RS12b** (fascia leggera) copre almeno:

- F4 e F5 di `autocad-splinedit` (precisione 4 e 25): primo e ultimo vertice,
  vertici sulla curva, entro la tolleranza; il numero dei vertici di AutoCAD
  solo nella `descrizione` (non è garantito);
- una spline chiusa (polilinea chiusa); precisione 0 e 99; le diagnosi:
  precisione −1 e 100 (dato 1), spline non valida (dato 0).

## Regole della tappa che valgono qui

- **Contratto:** `spline_fit.hpp` non cambia, commenti compresi. Se qualcosa
  manca o non torna, fermati come dice AGENTS.md.
- **La fascia:** solo dove la dice l'intestazione (#361 per i tratti, #362 per
  la metà degli intervalli); nessun caso la impone.
- **Gli interni** di PS2 e PS3 e le funzioni pubbliche di PS6, PS7 e PS10 si
  usano senza cambiarli.
- **Determinismo** (ADR 0023, punto 8): il coseno di metà tratto con
  `robust::sinCos`; ordine delle operazioni fisso.
- File comuni: nessuno. Cancelli solo i file dei tuoi riferimenti in
  `in-attesa/`.

## Test richiesti

- `spline_join_test.cpp`: la spline unita passa per gli estremi dei pezzi bit per
  bit e ripete ogni pezzo entro l'errore; invertire l'ordine e i versi dà la
  stessa curva al contrario; su dati generati in modo deterministico.
- `spline_join_test.cpp`: l'esempio di #468, catena di tre pezzi nel loro
  verso: il segmento (-1, 0)–(0, 0), la cubica con nodi `[0,0,0,0,1,1,1,1]`,
  controlli `[(0,0),(1,2),(2,2),(3,0)]` e pesi `[1,1,1,2]`, il segmento
  (3, 0)–(4, 0). Grado 3, nodi `[0,0,0,0,1,1,1,2,2,2,3,3,3,3]`, controlli
  `[(-1,0),(-2/3,0),(-1/3,0),(0,0),(1,2),(2,2),(3,0),(10/3,0),(11/3,0),(4,0)]`,
  pesi `[1,1,1,1,1,1,2,2,2,2]`; al parametro 3/2 il punto (5/3, 4/3), quello
  della cubica a 1/2. Il verso inverso: il segmento (3, 0)–(4, 0), la cubica e
  il segmento (-1, 0)–(0, 0), in quest'ordine e tutti invertiti, danno gli
  stessi nodi, i controlli in ordine inverso e i pesi
  `[1,1,1,1,1/2,1/2,1/2,1/2,1/2,1/2]`, con il punto (5/3, 4/3) al parametro
  3/2. Pesi e controlli con l'errore dell'intestazione.
- `spline_join_test.cpp`: l'esempio di #475, una spline non agganciata:
  la cubica con nodi `[0,1,2,3,4,5,6,7]`, controlli
  `[(0,0),(6,0),(0,6),(11,2)]` e pesi `[1,1,1,2]` (intervallo utile `[3, 4]`)
  e il segmento (4, 4)–(5, 4), nel loro verso. Grado 3, nodi
  `[3,3,3,3,4,4,4,5,5,5,5]`, controlli
  `[(4,1),(4,2),(2,4),(4,4),(13/3,4),(14/3,4),(5,4)]`, pesi
  `[1,1,1,7/6,7/6,7/6,7/6]`; al parametro 7/2 il punto (160/49, 142/49),
  quello della cubica allo stesso parametro. Il verso inverso: il segmento e
  la cubica, in quest'ordine e invertiti, danno nodi
  `[0,0,0,0,1,1,1,2,2,2,2]`, i controlli in ordine inverso e pesi
  `[1,1,1,1,6/7,6/7,6/7]`, con il punto (160/49, 142/49) al parametro 3/2.
  Pesi e controlli con l'errore dell'intestazione.
- `spline_polyline_test.cpp`: i vertici sono in ordine di parametro, ai nodi e
  alle metà; nessun intervallo diviso sta già entro la tolleranza fuori dalla
  fascia.
- I casi di RS12a e RS12b passano.

## Fatto quando

- `joinToSpline` e `toPolyline` sono realizzate come dichiara `spline_fit.hpp`.
- I casi di `[0.4-RS12a]` e `[0.4-RS12b]` passano e i loro file sono cancellati
  da `in-attesa/`.
- Il job del determinismo è verde.
- La CI è verde.

## Prova a secco dei riferimenti

J4 di `autocad-curve-modifica.dxf`: la spline per i tre punti di passaggio
della ricetta (310, 410), (320, 425), (335, 415), con i punti di controllo che
AutoCAD le ha dato (sono i primi cinque della spline unita, entità `AE`), e la
linea (335, 415)–(360, 430):

```json
{ "versione": 1, "id": "unione-j4-spline-linea", "componente": "geom2d",
  "ingresso": { "operazione": "joinToSpline",
    "pezzi": [
      { "curva": { "spline": { "grado": 3,
          "nodi": [0, 0, 0, 0, 18.02775637731994, 36.0555127546399,
                   36.0555127546399, 36.0555127546399, 36.0555127546399],
          "punti_di_controllo": [[310.0, 410.0], [312.9166666666666, 417.0833333333332],
            [318.75, 431.25], [329.5833333333333, 420.4166666666666], [335.0, 415.0]] } } },
      { "curva": { "segmento": { "inizio": [335, 415], "fine": [360, 430] } } } ] } }
```

`atteso` è `AE`: grado 3, 8 punti di controllo, pesi tutti 1 (razionale perché
entra una linea), nodi fino a 37,05551275463989. Negli altri casi: F4 di
`autocad-splinedit` con `toPolyline`.

- **Strumenti:** le forme `curva da unire` e `spline` di PS1, in «Dipende da» di
  RS12a e RS12b; il validatore di `main`. Le fonti (DXF e ricette) le registra
  RS0.
- **Dipendenze:** PS10 (`elevateDegree`), PS6 (`bounds`), PS3 (le radici), PS7
  (`nearest` per la proprietà `vertici_sulla_curva`).
- **Fonte:** `spline_fit.hpp` e ADR 0023 (le prove eseguite sulle unioni e
  sulle polilinee).
- **Regole già scritte:** i quarti di giro (#361), le curve chiuse (#359), i
  nodi oltre il dominio (#360), la metà degli intervalli (#362), i pesi alle
  giunzioni (#468), le spline non agganciate (#475).
- **Risposte condivise:** nessuna. Funzioni nuove; RT16 e RT21 di Tecnigrafo
  nascono dopo, con il sottomodulo a questo pacchetto o dopo.
