# [0.4-PS14] `geom2d`: approssimazione certificata con spline cubiche (interno)

- **Tappa:** 0.4 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** #401
- **Difficoltà:** impegnativa
- **Agente:** claude
- **Modello e impegno:** forte; impegno alto. Revisione di Codex in fascia
  forte
- **Riferimenti:** non servono: nessuna funzione pubblica. Test di unità; i
  casi di RS15a–RS15c lo provano attraverso `offsetCurve` (PS15)
- **Contratto:** nessuna intestazione pubblica; prepara la tolleranza e la
  forma dei pezzi di `free_offset.hpp` (`kRelativeOffsetSplineTolerance`,
  `kMaxOffsetControlPoints`, `SplineOffset`) per PS15
- **Dipende da:** PS2 (#371)
- **Sblocca in Tecnigrafo:** nulla direttamente; con PS15, PT19 (`OFFSET` di
  ellissi e spline)
- **Componente:** `geom2d`
- **Da leggere:** [ADR 0022](../../adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md)
  (Valutazione, «Dai file»: la forma delle spline di `OFFSET` di AutoCAD e il
  loro scarto; Decisione, punti 2, 5 e 6; Alternative); `free_offset.hpp`,
  `SplineOffset`; `geom2d/src/spline_meaning.hpp` (PS2), per la valutazione
  della spline che restituisci e per il suo controllo dei dati; la scheda
  sorella [PS15](PS15-parallela.md), che lo usa

## File

- `geom2d/src/cubic_approximation.hpp`, `geom2d/src/cubic_approximation.cpp`
  (nuovi, interni)
- `tests/geom2d/cubic_approximation_test.cpp` (nuovo)

Nessun `CMakeLists.txt`, nessun file del corpus.

## Cosa fare

Uno strumento interno che approssima con una spline cubica una curva piana che
chi chiama sa valutare con errore garantito: PS15 gli passa i pezzi della
parallela grezza. Non conosce l'offset: riceve una curva e una tolleranza.

L'intestazione interna `cubic_approximation.hpp`, documentata nel commento con
le prove accanto al codice:

- **l'ingresso**: un intervallo di parametri e una funzione che dà, per un
  parametro, il punto e le prime derivate, e per un intervallo di parametri
  l'inviluppo dei punti, con errore garantito (gli intervalli di
  `exact/interval.hpp`); se la curva è chiusa; i due estremi già arrotondati;
  la tolleranza T assoluta; il tetto dei punti di controllo;
- **l'uscita**: una `Spline` di grado 3, non razionale, con i nodi agganciati,
  nel verso della curva, che sta entro T dalla curva esatta **nei due versi**
  (ogni punto della spline vicino a un punto della curva, e viceversa), con
  gli estremi esattamente quelli dati; chiusa (primo e ultimo punto di
  controllo uguali bit per bit) quando la curva lo è; oppure «troppi punti di
  controllo» oltre il tetto. Il risultato passa il controllo dei dati di PS2;
- **il metodo** è la scelta del pacchetto, scritta nel commento con il perché:
  per esempio tratti di Hermite cubici con nodi interni doppi (continuità C1,
  come le spline di `OFFSET` di AutoCAD, ADR 0022, «Dai file»), divisi in modo
  adattivo finché la distanza garantita dalla curva sta sotto T. Il numero dei
  punti di controllo deve stare vicino a quello di AutoCAD: al più 1,5 volte
  sui casi O1–O5 dei file (ADR 0022, «Verifica»), che PS15 controlla;
- **la fine**: profondità massima scritta nel codice; un tratto che non scende
  sotto T entro la profondità o il tetto dà «troppi punti di controllo». Lo
  strumento non si arresta mai e non va in ciclo.

## Regole della tappa che valgono qui

- **La garanzia** è la parte delicata: la distanza nei due versi si dimostra
  con gli inviluppi (della curva e della differenza fra curva e cubica), non con
  un campionamento.
- **Determinismo** (ADR 0022, punto 9): calcolo nei `.cpp`, solo le operazioni
  di `interval.hpp`; ordine delle divisioni fisso; nessuna trigonometria.
- **Gli interni** di PS2 e delle tappe 0.2 e 0.3 si usano senza cambiarli.
- **Interfaccia interna:** `cubic_approximation.hpp` la usa PS15. Scrivila
  completa e documentata; PS15 non la cambia.
- File comuni: nessuno.

## Test richiesti

- `cubic_approximation_test.cpp`, con curve di prova scritte nel test (un
  cerchio, un'ellisse, una cubica, la parallela di una parabola, una curva con
  curvatura che varia molto):
  - la distanza nei due versi sotto T, controllata con una griglia fitta di
    parametri e il punto più vicino calcolato a parte;
  - gli estremi bit per bit; la chiusa con il primo e l'ultimo punto di
    controllo uguali;
  - il numero dei punti di controllo che scende quando T sale; il tetto;
  - la fine: inviluppi con raggio infinito, curve lontane 1e5 dall'origine,
    intervalli di parametri di un ulp: nessun arresto.

## Fatto quando

- `cubic_approximation.hpp` dà l'approssimazione con la garanzia nei due
  versi, la chiusura e il tetto, documentati con le prove accanto al codice.
- I test di unità passano.
- La CI è verde, compresi ASan/UBSan e clang-tidy.
