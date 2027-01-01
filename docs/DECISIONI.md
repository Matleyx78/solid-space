# Decisioni del responsabile

Decisioni del responsabile che cambiano le regole o le tappe, in ordine di data.
Stavano nella sezione "Decisioni" di [ROADMAP.md](ROADMAP.md) fino al
2026-10-31; si sono spostate qui perché la ROADMAP la leggono gli agenti
all'inizio di ogni sessione, e a loro la storia delle decisioni non serve: le
regole che ne derivano sono già in [AGENTS.md](../AGENTS.md),
[LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), negli ADR e nei piani delle
tappe.

Una decisione nuova si aggiunge in fondo, con la data, un titolo in grassetto e
i rimandi ai documenti che cambia.

- **2026-10-27: nuovo scopo.** solid-space diventa il kernel di Tecnigrafo e
  cresce a tappe piccole, nell'ordine in cui serve a Tecnigrafo
  ([ADR 0001](adr/0001-scopo-e-confini.md)). Le ambizioni del primo manifesto
  (topologia cellulare, coedge propria, raccordi propri, tolleranze rigide,
  grafo e matrici sparse, disuguaglianze, parità con Parasolid) passano
  nell'appendice "Non ora" di [VISIONE.md](VISIONE.md), con il dato che le
  riporterebbe nel piano.
- **2026-10-27: OCCT dietro una facciata.** Il nucleo è OCCT, visibile solo al
  componente `kernel`. Il responsabile chiude la discussione #104 di Tecnigrafo
  (confronto tra OCCT e un nucleo proprio) con questa scelta
  ([ADR 0002](adr/0002-componenti-e-dipendenze.md)).
- **2026-10-27: l'albero delle feature sta in solid-space** (componente
  `features`, senza interfaccia grafica), così si prova da solo. Comandi,
  interfaccia, annulla e ripeti e salvataggio nel `.cadx` restano a Tecnigrafo.
- **2026-10-27: il nome resta solid-space.**
- **2026-10-27: i due progetti hanno lo stesso responsabile.** Le interfacce tra
  i due si decidono insieme, in un ADR per parte quando serve.
- **2026-10-27: le tappe nascono da richieste di Tecnigrafo.** Le tappe 0.2–1.0
  del piano iniziale non sono più impegni (il loro testo resta nella storia di
  git). Ogni tappa parte da una richiesta e da un ADR di valutazione che decide se
  OCCT basta così com'è, se va corretto o migliorato, se serve un pezzo nostro o se
  il bisogno non spetta a solid-space
  ([ADR 0007](adr/0007-tappe-su-richiesta.md), accettato).
- **2026-10-27: tappa 0.1 chiusa e citazioni di tappe corrette.** Il responsabile
  dichiara chiusa la tappa 0.1 e, poiché le tappe del piano iniziale non esistono
  più, autorizza a correggere negli ADR e negli altri documenti le citazioni di
  tappe future per numero (ADR 0003, 0004, 0005 e 0006, ciascuno con la riga
  **Corretto:**).
- **2026-10-29: un flusso unico con Tecnigrafo.** Il responsabile corregge
  l'ADR 0007, che nessun codice attua ancora: una tappa di solid-space per ogni
  tappa di Tecnigrafo che chiede qualcosa, aperta insieme a quella; la
  valutazione porta il contratto (intestazioni pubbliche in bozza); la richiesta
  nasce e vive solo qui, con il modulo `richiesta`; ogni pacchetto unito è
  utilizzabile da Tecnigrafo; la verità geometrica sta in `tests/corpus/`. Le
  richieste #20–#23 della tappa 0.7 di Tecnigrafo formano la tappa 0.2. Lo stato
  delle richieste si legge nel Project «Tecnigrafo».
- **2026-10-29: architettura del piano.** Le decisioni e le costruzioni
  geometriche del piano stanno in un componente nuovo, `geom2d`, sopra
  `robust`, che tiene predicati esatti, calcolo deterministico e politica delle
  tolleranze ([ADR 0008](adr/0008-componente-geom2d.md), accettato). Le
  richieste #20, #21, #22 e #23 hanno esito 3, serve un pezzo nostro; le
  valutazioni di #23 e #20 sono gli [ADR 0009](adr/0009-regola-delle-tolleranze-del-piano.md) e
  [0010](adr/0010-posizione-e-intersezioni-nel-piano.md), accettati con il loro
  contratto: le intestazioni pubbliche di `robust` e `geom2d` che dichiarano.
  Le valutazioni di #21 e #22 sono gli
  [ADR 0011](adr/0011-raccordi-e-tangenze-nel-piano.md) e
  [0012](adr/0012-curva-parallela-nel-piano.md), accettati con il loro
  contratto: le intestazioni `tangency.hpp` e `offset.hpp` di `geom2d`.
- **2026-10-29: decisioni per la tappa 0.2.** Preparando il piano, il
  responsabile decide: `atan2` segue lo standard C anche per gli zeri, cioè
  `atan2(±0, −0)` vale ±π (il commento di `trigonometry.hpp` si allinea con il
  pacchetto P5, issue `contratto` #31); `std::bad_alloc` è l'unica eccezione
  che può attraversare un'interfaccia pubblica ([ADR 0003](adr/0003-convenzioni.md),
  corretto); le copie dei file esterni in `tests/corpus/esterni/` sono
  obbligatorie e sono riferimenti, come in Tecnigrafo
  ([ADR 0005](adr/0005-formato-dei-casi-di-verifica.md), corretto); l'elenco dei
  casi in attesa è l'unica eccezione alla regola che lega con "Dipende da" i
  pacchetti che toccano gli stessi file
  ([LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), "Preparare il piano"), come
  già si fa in Tecnigrafo.
- **2026-10-31: la lista dei casi in attesa diventa una cartella.** Il
  responsabile sostituisce `tests/corpus/in-attesa.txt` con
  `tests/corpus/in-attesa/`, un file per blocco di riferimenti (`0.2-R4a.txt`):
  il pacchetto di riferimenti aggiunge il suo file e quello di lavoro lo
  cancella, quindi nessun file è condiviso e cade l'eccezione alla regola
  "Dipende da" decisa il 2026-10-29, perché con un file solo 11 delle 13 pull
  request di riferimenti aperte andavano in conflitto. L'[ADR 0005](adr/0005-formato-dei-casi-di-verifica.md),
  punti 1, 4, 5 e 7, è corretto, [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md)
  è aggiornato e la scheda della tappa 0.2 lo registra in "Modifiche al piano".
- **2026-10-31: due chiarimenti alla curva parallela.** I pacchetti di
  riferimenti R14a e R14c (issue #60 e #62) si sono fermati su due punti in cui
  il contratto non tornava, e il responsabile decide: con distanza zero
  `offsetCurve` dà la curva stessa e `offsetPolyline` dà `failed` con
  `meetsOriginal`; due curve sovrapposte non si incontrano, quindi il caso g di
  `autocad-offset.dxf` con distanza 5, dove AutoCAD chiude la giunzione con due
  archi, dà `failed` con `openJoint`. Chiudere la giunzione come AutoCAD, se
  servirà a Tecnigrafo, nascerà da una richiesta. Correggono l'[ADR
  0012](adr/0012-curva-parallela-nel-piano.md) (riga **Corretto:**), i commenti
  di `offset.hpp` e la scheda di P14.
- **2026-10-31: estremo libero e inversione di 180° nella curva parallela.** I
  pacchetti di riferimenti R14a e R14c (issue #60 e #62), ripresi dopo la
  correzione precedente, si sono fermati di nuovo su due punti in cui il
  contratto non determinava il risultato, e il responsabile decide: togliere un
  pezzo che le giunzioni girano al contrario non ripristina l'estremo del suo
  vicino, e l'estremo rimasto libero di una polilinea aperta conserva il taglio
  (la L `[(0,0),(4,0),(4,20)]` con distanza 5 dà il solo lato lungo, da (−1, 5) a
  (−1, 20)); con tangenti esattamente opposte l'arco di giunzione è la
  semicirconferenza che continua in tangenza i pezzi spostati, oraria per
  distanza positiva e antioraria per negativa, perché l'altra ripercorre la
  polilinea di partenza e di norma dà `meetsOriginal`. Correggono l'[ADR
  0012](adr/0012-curva-parallela-nel-piano.md) (riga **Corretto:**), i commenti
  di `offset.hpp` e la scheda di P14.
- **2026-10-31: Claude Max, Copilot Pro e la quota di Gemini 4 Argon.** Il
  responsabile ha il piano Max di Claude e Copilot Pro, e la quota settimanale
  di Gemini 4 Argon basta a uno o due pacchetti di riferimenti. Decide, dalla
  tappa che corrisponde alla 0.8 di Tecnigrafo (la 0.2 resta com'è), come in
  Tecnigrafo (Matleyx78/tecnigrafo#427):
  - Claude prende tutti i pacchetti impegnativi e la maggior parte dei medi, con
    Opus anche per i medi; può lavorare in più sessioni nello stesso momento con
    la sola etichetta `agente:claude` (`agente:claude-2` resta solo sulle issue
    già aperte, che prende qualunque sessione di Claude);
  - Codex scrive i riferimenti con calcoli delicati dei pacchetti di Claude, in
    fascia forte, e fa i pacchetti facili e medi che il piano non dà a Claude;
  - Gemini 4 Argon non ha pacchetti nel piano: se ha quota, il responsabile gli
    passa un pacchetto di Codex cambiandone l'etichetta;
  - Copilot serve solo come revisione mirata delle pull request impegnative,
    chiesta dal responsabile; non prende pacchetti e non apre pull request.

  Regole in [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md) ("Chi fa cosa",
  "Modello e impegno", sezioni 2 e 6) e in [AGENTS.md](../AGENTS.md) (la tua
  etichetta, cartelle di build).
- **2026-10-31: cinque chiarimenti al contratto della curva parallela.** Su
  decisione del responsabile (issue #103, dopo l'analisi di AutoCAD, BricsCAD e
  OpenCAD Studio): al passo 3 i pezzi girati al contrario si tolgono tutti
  insieme prima di ricalcolare le giunzioni; la giunzione su un arco si
  raggiunge con la rotazione più breve dall'estremo spostato (a mezzo giro
  esatto o con ampiezza di un giro o più dà `failed` con `selfIntersection`);
  una polilinea chiusa con un solo pezzo rimasto dà `failed` con `openJoint`; se
  nessun pezzo resta dopo i passi 1, 3 e 4 l'esito è `vanished`; un pezzo
  ridotto a un punto al passo 4 rende `simple` falso; l'indice di un arco di
  giunzione tra pezzi resi consecutivi da vertici ripetuti è il vertice alla fine
  del pezzo di partenza di A. Correggono l'[ADR 0012](adr/0012-curva-parallela-nel-piano.md)
  (terza riga **Corretto:**), i commenti di `offset.hpp`, la scheda di P14 e la
  scheda della tappa 0.2 in "Modifiche al piano".
- **2026-11-01: cerchi tangenti, due chiarimenti al contratto.** Su decisione
  del responsabile (issue #66, dopo la pull request #120 del pacchetto P15): un
  centro di cerchio tangente oltre `kMaxCoordinate` (due rette quasi parallele)
  dà la diagnosi `outOfDomain` sul raggio (dato 2) e nessun cerchio, perché
  `TangentCircles` non ha un conteggio dei punti omessi e nessun cerchio si
  toglie in silenzio; il cerchio che coincide con una curva circolare (stesso
  centro, raggio uguale) la tocca ovunque e non è un cerchio tangente, quindi non
  si elenca. Correggono l'[ADR 0011](adr/0011-raccordi-e-tangenze-nel-piano.md)
  (prima riga **Corretto:**), i commenti di `tangency.hpp` (nessuna
  dichiarazione) e la scheda della tappa 0.2 in "Modifiche al piano".
- **2026-11-01: il contratto si rivede prima dei pacchetti.** Nella tappa 0.2
  cinque contratti si sono rivelati incompleti a lavori iniziati (issue #31, #66
  e #103, pull request #97 e #99), e l'ultimo è emerso in una chat che faceva
  altro, mentre un altro pacchetto lavorava sulla stessa intestazione. Da qui:
  (A) ogni tappa che realizza intestazioni del contratto comincia con il
  pacchetto `[X.Y-C]`, revisione del contratto con una lista fissa, di un
  agente diverso da chi ha scritto l'ADR (di norma Codex), appena gli ADR sono
  accettati, da cui dipendono riferimenti, lavoro e le schede di Tecnigrafo che
  usano il contratto; (B) un pacchetto non si prende se c'è una issue
  `contratto` aperta sulle sue intestazioni; (C) ogni agente rilegge il
  contratto con la lista prima di scrivere codice o casi, e se trova un buco si
  ferma senza scegliere; (D) chi cambia un'intestazione avvisa i pacchetti in
  lavorazione che la usano, e ogni pacchetto controlla prima della pull request
  che le sue intestazioni non siano cambiate in `main`. Inoltre le pull request
  chiudono le issue con `Closes #N`. Correggono l'[ADR 0007](adr/0007-tappe-su-richiesta.md)
  (punto 15, seconda riga **Corretto:**) e cambiano [AGENTS.md](../AGENTS.md),
  [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), [ROADMAP.md](ROADMAP.md) e i
  modelli della tappa e del pacchetto; la lista sta nel nuovo
  [CONTRATTI.md](CONTRATTI.md). Valgono dalla prossima tappa per il pacchetto
  `C`, da subito per B, C e D (nella tappa 0.2 restano P14, P16, P17 e P18).
- **2026-11-01: raccordi oltre il dominio.** Su decisione del responsabile
  (issue #70, pull request #123 del pacchetto P16): quando la regola 3 di
  `fillet` incontra un centro di cerchio tangente oltre `kMaxCoordinate`, o la
  regola 2 (raggio zero) uno spigolo oltre `kMaxCoordinate`, `fillet` dà la
  diagnosi `outOfDomain` sul raggio (dato 2), come `tangentCircles` e
  `tangentCircleNear`, e non `none`: il raccordo esiste, ma fuori dal dominio.
  Correggono l'[ADR 0011](adr/0011-raccordi-e-tangenze-nel-piano.md) (seconda
  riga **Corretto:**), il commento di `fillet` in `tangency.hpp` (nessuna
  dichiarazione), la scheda di P16 e la scheda della tappa 0.2 in "Modifiche al
  piano".
- **2026-11-01: bulge della curva parallela.** Su decisione del responsabile
  (issue #127, trovata da Codex nella revisione della pull request #124 di P14):
  il contratto di `offset.hpp` si contraddiceva, perché per un arco quasi intero
  con una corda di pochi ulp tenere il bulge mentre si arrotondano gli estremi
  sposta l'arco ben oltre `kRelativeOffsetError`, anche in `offsetCurve` (P13).
  Scelta 1 della issue: il bulge di ogni arco del risultato è quello dell'arco
  tra gli estremi arrotondati con il centro nel punto del loro asse più vicino
  al centro esatto (regola esatta in `offset.hpp`); se l'arco così costruito
  esce da `kRelativeOffsetError`, l'esito è `failed`, mai quando sta entro metà
  dell'errore: per `offsetCurve` solo con un pezzo curvo, per `offsetPolyline`
  con il nuovo motivo `notRepresentable`, aggiunto in fondo a `OffsetFailure`
  (l'unica dichiarazione che cambia). Correggono
  l'[ADR 0012](adr/0012-curva-parallela-nel-piano.md) (quarta riga
  **Corretto:**), i commenti di `offset.hpp`, le schede di P13 e P14 e la scheda
  della tappa 0.2 in "Modifiche al piano", che aggiunge R19 (codex) e P19
  (claude) per realizzarla.
- **2026-11-01: si rivedono anche le correzioni del contratto.** La pull
  request #128 ha applicato la decisione della issue #127 fissando il bulge
  della curva parallela dati gli estremi arrotondati, ma ha lasciato liberi gli
  estremi entro l'errore: cinquanta minuti dopo il merge R19 (#129) si è
  fermato perché due scelte lecite danno esiti diversi (issue #132). Nello
  stesso giorno, in Tecnigrafo, P15 (Matleyx78/tecnigrafo#359) si è fermato su
  un buco dello stesso tipo nella sua scheda: due tagli distinti con gli stessi
  valori arrotondati. Da qui: (A) ogni pull request che cambia un'intestazione
  del contratto già accettata, anche solo un commento e anche quella di un
  pacchetto `[X.Y-C]`, porta in testa **Revisione del contratto: da fare** e
  prima del merge la rivede con la lista un agente diverso da chi l'ha scritta
  (di norma Codex), con un verbale nella pull request; (B) la lista ha due
  punti nuovi: 10, scelte libere entro un errore che cambiano un esito
  discreto; 11, informazioni decise esattamente che non arrivano al chiamante;
  (C) la tappa 0.2 fa ora la revisione che non ha avuto per `offset.hpp` e
  `tangency.hpp`, con il pacchetto `[0.2-C]` (#133), da cui dipendono R19 e
  P19. Correggono l'[ADR 0007](adr/0007-tappe-su-richiesta.md) (punto 15,
  terza riga **Corretto:**) e cambiano [CONTRATTI.md](CONTRATTI.md),
  [AGENTS.md](../AGENTS.md), [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md) e
  la scheda della [tappa 0.2](tappe/0.2-geometria-del-piano.md) in «Modifiche
  al piano».
- **2026-11-01: decisioni della revisione C del contratto (#133).** Il
  responsabile decide nelle issue #132 e #135–#144 e nei commenti della #133:
  - **#132:** ogni vertice restituito dall'offset, anche dritto, tagliato,
    prolungato o di giunzione, è il double più vicino per coordinata, pareggio
    al pari. Bulge e rappresentabilità si calcolano su quei double. Estremi
    arrotondati coincidenti di un arco non nullo danno `failed` per
    `offsetCurve`, `failed` / `notRepresentable` per `offsetPolyline`, senza
    scartare l'arco come puntiforme. R19 e P19 si allargano a tutti i vertici
    e ai percorsi già uniti di P13/P14, difficoltà invariata.
  - **#135:** dopo le due tangenze esatte, `TangentCircles::circles` si ordina
    per centro esatto, x e poi y; `tangentCircleNear` e `fillet` ereditano il
    primo della lista a parità di punteggio. Nell'esempio il primo centro è
    (−0,5, 0), come nel codice già unito.
  - **#136, #137, #138, #143, #144:** ogni costruzione restituita è nel dominio
    di `curves.hpp`: coordinate, raggi e punto m dei pezzi curvi
    entro `kMaxCoordinate`. Si controllano i dati, mai l'estensione geometrica;
    nessuna costruzione fuori dominio si restituisce o si omette in silenzio.
    `tangentsFrom` dà `outOfDomain` sul dato 1 per tangenze fuori dominio;
    `tangentCircles`, `tangentCircleNear` e `fillet` sul dato 2 per centri o
    tangenze, con fallimento dell'intera chiamata. In `fillet` vale anche per
    regola 1 (centro, raggio costruito, tangenze e piede), spigoli di regola 2
    e punto m della forma con bulge. `offsetCurve` dà `outOfDomain` sul dato 1
    per risultato fuori dominio (anche raggio e punto m); zero conserva la curva
    valida e i suoi bit, con `done`. `offsetPolyline` controlla soltanto i dati
    del risultato finale dopo i passi 1–4, con `failed` / `beyondDomain`;
    intermedi poi tagliati o rimossi non contano, nessuna diagnosi di risultato
    ereditata da `offsetCurve`. La garanzia dei casi semplici richiede anche
    il risultato esatto e il punto m dai double restituiti nel dominio.
  - **#139, #140:** regola generale di `curves.hpp`, per tutti i limiti di
    errore geom2d: scala max(M, |p|, 2^-1022), o max(M, |s|, 2^-1022) per
    stazioni e lunghezze. Nei subnormali il limite dei punti è 2^-1070,
    quello di stazioni e curve 2^-1068. Nessun cambiamento delle decisioni
    esatte, del dominio o delle diagnosi. R20 (#146, codex) scrive i casi;
    P20 (#145, claude) li rende obbligatori e corregge solo se falliscono,
    senza cambiare contratto né predicati esatti. P18 dipende anche da P20.
  - **#141, #142:** regola unica in «Checking the data» di `curves.hpp`:
    ingressi per numero di `Diagnosis::input`, ciascuno per intero; prima
    diagnosi applicabile, dentro una curva invalidValue, outOfDomain,
    degenerateCurve. Polilinea per pezzi in ordine di `pieces()`, primo pezzo
    errato con vertice nel messaggio; scartati i pezzi puntiformi, nessun
    pezzo rimasto dà degenerateCurve sul dato 0 prima degli ingressi seguenti.
    Valori non appartenenti a un pezzo, come l'ultimo bulge aperto, ignorati.
    Diagnosi specifiche come notCircular seguono i dati dello stesso ingresso
    e precedono gli ingressi seguenti; tutti i dati prima delle costruzioni
    (#150), anche quando queste portano un input precedente. Per fillet il raggio si valida anche
    con rette parallele, prima delle regole geometriche.
  Correggono i soli commenti di `curves.hpp`, `offset.hpp`, `tangency.hpp`, gli
  ADR 0010, 0011 e 0012 con riga **Corretto:** e le schede interessate; C è esteso
  ai commenti generali di `curves.hpp`. Il piano aggiunge R20/P20 e allarga
  R19/P19. Le dichiarazioni e i casi di riferimento non cambiano in C. La
  pull request unica chiude C e i buchi, e passa la revisione delle correzioni
  da un agente diverso dall'autore prima del merge (CONTRATTI.md).

- **2026-11-01: correzioni dopo la revisione della PR #147, decisioni #148–#152.**
  Il responsabile distingue il principio del dominio dai risultati degeneri,
  regolati funzione per funzione (#132, #148, #152):
  - **#148:** pezzo dritto non degenere con estremi arrotondati coincidenti:
    `offsetCurve` dà `failed`; `offsetPolyline` lo scarta dopo i vertici e
    prima dei bulge e dei controlli finali, con la sua origine e `simple`
    falso. Se non resta nulla, `failed` / `notRepresentable`, non `vanished`.
    La garanzia dei casi semplici esclude anche il collasso per arrotondamento.
  - **#149:** dominio sul valore esatto di coordinate, centri, vertici,
    tangenze e raggi, anche se il double più vicino tornerebbe entro K.
    Un esatto entro K non si restituisce oltre K: se serve si limita a ±K
    l'arrotondamento. Nessun nuovo obbligo del double più vicino per centri e
    tangenze. Il punto m dei pezzi curvi restituiti si ricostruisce esattamente
    dai double restituiti. In `offsetPolyline` contano solo i vertici esatti
    finali dopo i passi 1–4; gli altri controlli restano sui double restituiti.
  - **#150:** tutti i dati, in ordine di input e con le diagnosi specifiche
    come `notCircular`, prima delle costruzioni, anche se la diagnosi di
    costruzione porta un input precedente. In regola 3 di `fillet`, prima
    `ambiguousPick`, poi le costruzioni, `infinitelyMany` e i candidati.
  - **#151:** `tangentsFrom` controlla solo i punti elencati: con `none` un
    punto escluso dall'arco, anche oltre K, non fa fallire; con `extended`
    tutti i punti sono controllati. Non cambia l'eredità di `tangentCircles`
    nei chiamanti, che falliscono anche per un candidato non scelto.
  - **#152:** se `onFirst.point` e `onSecond.point` restituiti coincidono,
    bulge 0, `Arc` col raggio dato e le proprie regole. La coincidenza può
    dipendere dalla scelta lecita dei punti entro l'errore: un riferimento
    non impone uno dei due rami. Si verifica condizionatamente; se il formato
    non lo permette, test di unità in P20. La forma con bulge può essere un
    punto: Tecnigrafo usa allora l'`Arc`.
  L'ADR 0010 entra nei file autorizzati di C, con riga **Corretto:** e
  pavimento 2^-1022 anche per `endpoints` e `length`; P7, P10 e P11 restano
  invariate. «First piece with invalid data» chiarisce lo scarto dei pezzi
  esattamente puntiformi. I controlli finali di `offsetPolyline` seguono
  l'ordine dell'elenco, primo fallimento decisivo, prima `beyondDomain`.
  R19/P19 coprono #148 e #149 (e P19 corregge l'ordine finale se necessario).
  R20 aggiunge due o tre casi subnormali di `endpoints` e `length` (arco e
  segmento), confine K ed esempi #150–#152; il testo della #146 lo aggiorna
  il responsabile. P20 aggiunge `curves.cpp` ai file solo se servono e copre
  #149–#152 se il codice già unito non le rispetta, difficoltà impegnativa,
  `Contratto:` invariato. Nessuna implementazione o caso modificato da C.
  Le decisioni entrano nella stessa PR #147, con `Closes #148`–`Closes #152`,
  da rivedere di nuovo sulle sole funzioni toccate secondo CONTRATTI.md.

- **2026-11-01: ulteriori decisioni della revisione della PR #147 (#153–#156).**
  - **#153:** in `offsetCurve`, estremi e raggio esatti fuori dominio danno
    `outOfDomain`, dato 1, prima di `failed`, anche con estremi arrotondati
    coincidenti o bulge non rappresentabile. `failed` vale solo con quei
    valori esatti nel dominio; m si controlla dai double solo per una curva
    restituita. La polilinea scarta invece prima i dritti collassati e
    controlla solo il risultato finale: lo stesso pezzo da solo può dare
    `failed` / `notRepresentable`. P13, P19 e R19 allineate; P19 corregge
    l'ordine già unito se necessario, R19 aggiunge l'esempio curva/polilinea.
  - **#154:** dominio esatto della polilinea sugli estremi dei pezzi rimasti
    dopo lo scarto dei dritti collassati. Ai vertici condivisi si controllano
    entrambi i precursori esatti, fine del precedente e inizio del successivo;
    estremi solo di pezzi scartati non contano. m resta dai double restituiti.
    P14, P19 e R19 allineate; P19 adegua se serve, R19 aggiunge l'esempio.
  - **#155:** in `fillet`, tangenze e bulge liberi entro l'errore possono dare
    m ricostruito entro o oltre K: al confine sono leciti `found` oppure
    `outOfDomain` sul dato 2. Un riferimento non impone l'esito: con `found`
    punti e arco entro gli errori e m entro K; con `outOfDomain`, dato 2.
    Nessun obbligo del double più vicino o di un m sempre entro K. P16 e P20
    allineate; P20 non cambia codice per questa decisione e R20 non impone
    l'esito al confine, come nella #152.
  - **#156:** il principio del dominio di `curves.hpp` (esatto, limite ±K,
    m dai double, nessuna omissione silenziosa) vale solo per costruzioni di
    `offset.hpp` e `tangency.hpp`. Gli estremi di `endpoints` e delle
    sovrapposizioni di `intersect` e `intersectAlong` restano entro l'errore
    anche oltre K; i punti comuni isolati oltre K restano omessi e contati
    (`omittedBeyondDomain`). `endpoints`, `intersect`, `intersectAlong` e
    `intersection.hpp` invariati; nessun pacchetto nuovo, P7/P10/P11 invariate.
  Solo commenti delle intestazioni, ADR 0010–0012, schede elencate dalle
  decisioni e questo registro nella stessa PR #147, con `Closes #153`–
  `Closes #156`. Nessuna dichiarazione, implementazione o caso modificato.
  La nuova revisione del contratto sulle sole funzioni toccate spetta a un
  agente diverso dall'autore, prima del merge.

- **2026-11-02: fascia di confine di fillet (#157).** Su decisione del
  responsabile nella #157, la fascia è quella dell'errore dell'arco:
  `kRelativeArcError * max(M, |p|, 2^-1022)`. Quando un punto dell'arco esatto
  ha una coordinata il cui valore assoluto supera K meno quell'errore, una
  scelta lecita può dare `found` oppure `outOfDomain` sul dato 2 per m
  ricostruito; più lontano dal confine, m ricostruito è nel dominio.
  Cambiano soltanto la frase nel commento di `fillet` in `tangency.hpp`,
  l'ADR 0011 (punto 8 e riga **Corretto:**), le schede P16 e P20 e questo
  registro, nella stessa PR #147 con `Closes #157`. Il resto del commento e
  tutte le dichiarazioni restano invariati. P20 non cambia codice; R20 non
  impone l'esito dentro la fascia.

- **2026-11-02: esatto dove serve (operazione snellimento, #160).** Tre
  decisioni e un principio, nell'[ADR 0013](adr/0013-esatto-dove-serve.md):
  1. restano esatte le decisioni (lato, incontri, coincidenza, diagnosi e loro
     ordine, pezzi della curva parallela che sopravvivono); le costruzioni si
     garantiscono solo entro gli errori già dichiarati, senza dire quale
     `double` esce; restano il determinismo, i valori copiati o fissati per
     struttura, il confine esatto di `kMaxCoordinate` e le costanti angolari;
  2. il dominio in basso è 2^-50: il pavimento 2^-1022 cade, le formule
     degli errori tornano max(M, |p|) e max(M, |s|), e i limiti valgono per
     dati di grandezza M almeno 2^-50 (una sola frase, in testa a
     `curves.hpp`); sotto 2^-50 si garantiscono solo niente crash, niente
     risultati fuori dominio e il determinismo; i subnormali escono dal
     contratto delle costruzioni, mentre le decisioni di `robust` e `geom2d`
     restano esatte per ogni `double` finito;
  3. un buco è visibile quando cambia l'esito o la diagnosi, il numero o
     l'ordine delle entità, o una coordinata di più di epsilon (ADR 0009): lo
     decide il responsabile; gli altri li sceglie chi implementa, nel modo più
     semplice, scritto nel commento dell'intestazione, fissato da un test e
     segnalato nella pull request;
  4. un esito che dipende solo da quale `double` una costruzione sceglie entro
     il suo errore è libero dentro la sua fascia, deterministico, e nessun caso
     del corpus lo impone; per la curva parallela la fascia è quella degli
     estremi esatti a meno di due errori di punto, e degli archi quasi interi
     con la corda di pochi ulp; le #152, #155 e #157 di `fillet` ne sono
     applicazioni.

  Cambiano l'ADR 0013 (nuovo), una riga **Corretto:** negli ADR 0010–0012,
  [AGENTS.md](../AGENTS.md) e [CONTRATTI.md](CONTRATTI.md) (la regola 3 e il
  punto 10 della lista). Seguono, in pull request separate: i commenti di
  `curves.hpp`, `offset.hpp` e `tangency.hpp` (`intersection.hpp` resta
  com'è), i casi del corpus con valori costruiti, il controllo di simmetria di
  `tangentCircles` e il piano 0.2 (P19 senza l'obbligo del `double` più
  vicino, R19 di conseguenza; P20 «dominio delle tangenze» #149–#151, R20 con
  i soli casi al confine `kMaxCoordinate`; C chiusa).

- **2026-11-02: estremi delle linee allineate unite (#158).** Su decisione
  del responsabile nella #158 (buco trovato dalla P22 della tappa 0.7 di
  Tecnigrafo, Matleyx78/tecnigrafo#373 punto 3, e classificato come buco nel
  contratto in Matleyx78/tecnigrafo#476): `JOIN` unisce linee allineate dal
  primo all'ultimo estremo lungo la sorgente, ma nessuna funzione del
  contratto ordinava quegli estremi, e due estremi possono avere la stessa
  proiezione esatta. Scelta 2 della issue: `coincidence.hpp` dà direttamente
  i due estremi del segmento unito con la funzione nuova `joinAligned`
  (l'unica dichiarazione che cambia). Gli estremi sono quelli della sorgente,
  poi quelli di ogni altro segmento nell'ordine dato; lungo la sorgente vuol
  dire per (p − inizio) · (fine − inizio), deciso esattamente; a parità
  esatta vince il primo in quell'ordine, la sorgente prima, sia per l'inizio
  sia per la fine. Nessuna tolleranza, nessun controllo dell'allineamento,
  punti restituiti come sono nei dati; diagnosi dei dati di ogni segmento
  (sorgente dato 0, `others[i]` dato i + 1). Correggono
  l'[ADR 0009](adr/0009-regola-delle-tolleranze-del-piano.md) (riga
  **Corretto:**, punto 5 e Contratto), i commenti di `coincidence.hpp` e la
  scheda della tappa 0.2 in "Modifiche al piano", che aggiunge R21 (codex) e
  P21 (claude) per realizzarla.

- **2026-11-03: AGENTS.md a nucleo e due regole nuove (operazione snellimento,
  #160, passo 4).** [AGENTS.md](../AGENTS.md) diventa un nucleo sempre letto
  (dove si scrive, presa in carico, regole che non si possono violare, quando
  fermarsi con «Buchi visibili e no», prima di dichiarare finito, commit e pull
  request) e una tabella «Se ... leggi anche ...» con segni oggettivi, che
  instrada agli otto file di [agenti/](agenti/), con gli stessi nomi in
  Tecnigrafo. Il testo uscito dal nucleo sta lì, sotto i titoli che aveva o in
  sezioni che dicono da dove viene, con i soli rimandi adeguati; una sezione
  citata come AGENTS.md, "<titolo>", che il nucleo non ha, sta nel file con lo
  stesso titolo. [GEMINI.md](../GEMINI.md) rimanda al nucleo e alla
  tabella. Le regole nuove:
  1. una pull request che tocca solo documenti, commenti o casi di riferimento
     non si compila in locale: la verifica la fa la CI (nucleo, «Prima di
     dichiarare il lavoro finito»; [comandi.md](agenti/comandi.md),
     [riferimenti.md](agenti/riferimenti.md), [chiusura.md](agenti/chiusura.md));
  2. nella revisione, un caso che sta entro un errore dichiarato dal confine di
     `kMaxCoordinate` o da un'altra soglia del contratto si chiude dichiarando
     la fascia ([ADR 0013](adr/0013-esatto-dove-serve.md), punto 4): il
     revisore lo segnala come non bloccante, senza issue `contratto` e senza
     decisione del responsabile; l'autore scrive la fascia nella stessa pull
     request, nel commento dell'intestazione, senza un altro giro di revisione
     ([revisione.md](agenti/revisione.md), [contratto.md](agenti/contratto.md)).

- **2026-11-03: analisi notturna con SonarQube Cloud (#172).** Il responsabile
  aggiunge un'analisi di SonarQube Cloud del solo ramo `main`, ogni notte verso
  le 02:00 italiane (cron `17 1 * * *`, in UTC) e a mano con
  `workflow_dispatch`, nel workflow separato `.github/workflows/sonar.yml`, che
  non tocca `ci.yml`. Nessuna analisi sulle pull request né sui push, nessuna
  copertura dei test per ora. L'azione `SonarSource/sonarqube-scan-action` è
  fissata a uno SHA preciso; il C++ si analizza dal `compile_commands.json` del
  preset `release` (`build/release/compile_commands.json`), senza Build
  Wrapper, con la configurazione in `sonar-project.properties`. L'analisi
  automatica di Sonar è spenta e il token sta nel secret `SONAR_TOKEN`.

- **2026-11-04: rappresentabilità degli archi di offset (#177).** Il responsabile
  sceglie l'opzione 2: estremi dei pezzi curvi entro 2^-51 · max(M, |p|) per
  coordinata, anche ai vertici condivisi con un pezzo dritto. Con estremi
  distinti e limiti d'errore applicabili, fino a 2π − 1/4 radianti il bulge
  non causa un fallimento di rappresentabilità. P19 dimostra la soglia e
  prova la fascia oltre di essa. Restano i controlli per estremi coincidenti
  e gli altri motivi di fallimento. I casi R19 già pubblicati restano validi.

- **2026-11-04: scala dell'errore dell'offset per pezzo (#181).** Il responsabile
  sceglie l'opzione 1. La distanza ammessa in entrambe le direzioni per un
  pezzo finale è `kRelativeOffsetError` · max(M, S), con S massimo valore
  assoluto delle coordinate su tutto il pezzo esatto. I limiti dei vertici
  mantengono la scala del singolo vertice. La soglia della #177 si verifica
  con questa scala in P19. I casi R19 restano applicabili.

- **2026-11-04: parte di ciascuna curva tenuta dal raccordo (#184).** Su
  richiesta della P19 della tappa 0.7 di Tecnigrafo (Matleyx78/tecnigrafo#367),
  dove l'agente si era fermato: la `Location` dei punti di tangenza non dice se
  si tiene la parte dall'inizio al punto o dal punto alla fine, né, per un arco
  con il punto `afterEnd`, quale estremo si prolunga. Il responsabile sceglie la
  strada B2, il contratto lo dice per ciascuna curva, e decide:
  1. ogni curva tiene la parte che prosegue l'arco di raccordo nel suo punto di
     tangenza, come AutoCAD;
  2. se il punto di tangenza è fuori dalla curva, si prolunga l'estremo che
     prosegue il raccordo, come AutoCAD (nel caso e di `autocad-raccordi.dxf`
     è l'inizio dell'arco): non è una regola fissa;
  3. con raggio zero (spigolo) o punti di tangenza coincidenti, ogni curva
     tiene la parte dalla parte del punto indicato rispetto allo spigolo, come
     CHAMFER;
  4. con le curve scambiate o i versi invertiti, la stessa parte geometrica.

  La forma del dato la propone la pull request del contratto: `KeptPart`
  (`fromStart`, `toEnd`) e i campi `keepFirst` e `keepSecond` di `Fillet`,
  decisi esattamente dalla regola 5 di `fillet` in `tangency.hpp`. Correggono
  l'[ADR 0011](adr/0011-raccordi-e-tangenze-nel-piano.md) (riga **Corretto:**)
  e la scheda della tappa 0.2 in "Modifiche al piano", che aggiunge R22 (codex)
  e P22 (claude) per realizzarla; Matleyx78/tecnigrafo#367 aspetta anche P22.

- **2026-11-04: precisazioni al contratto di `fillet` (#185).**
  - **#186:** la simmetria della #184 vale a parità di geometria scelta.
    Restano il pareggio a favore della fine nella regola 1 e il verso
    antiorario dalla prima alla seconda tangenza nella regola 4.
  - **#187:** se la parte che prosegue il raccordo richiederebbe di far
    tornare indietro la curva oltre l'estremo da conservare, `fillet` dà
    `radiusTooLarge` senza raccordo. Tecnigrafo mostra «Radius is too large.»
    e lascia il disegno com'è.
  - **#188:** con raggio zero o tangenze esattamente coincidenti, per un
    arco si tiene la parte che contiene il punto indicato, secondo l'ordine
    lungo la curva. Se lo spigolo è fuori dall'arco e le due parti contengono
    il punto, si prolunga l'estremo con il prolungamento angolare minore,
    confrontato esattamente. In parità esatta, `ambiguousPick`. Per le
    rette vale CHAMFER.

- **2026-11-04: come si rivede (blocco di P19).** Il responsabile decide due
  regole per le revisioni, la prima perché fermava P19:
  1. una garanzia del contratto si verifica con i test, non con dimostrazioni
     matematiche: il revisore che teme un ramo non coperto chiede un test che lo
     raggiunga, non un lemma (lo stesso nella #489 di Tecnigrafo);
  2. il revisore serve a far arrivare il lavoro al merge, non a fermarlo: blocca
     solo un errore vero o una regola persa. Se una regola esistente risponde, la
     applica e va avanti; i dubbi di forma li scrive come non bloccanti. Prima di
     dichiarare un buco controlla se una regola esistente lo decide già (dati
     fuori dominio, ADR 0035 di Tecnigrafo, punto 23; pezzi degeneri, ADR 0036 di
     Tecnigrafo, punto 5; fasce, [ADR 0013](adr/0013-esatto-dove-serve.md), punto
     4): se sì, lo scrive come applicazione di quella regola, non come buco, e non
     blocca il merge. Dati privi di senso pratico (lunghezze sotto la tolleranza,
     ampiezze di un ulp) si trattano con queste regole.

  Regole in [revisione.md](agenti/revisione.md) («A che cosa serve la revisione»,
  «Prima di dichiarare un buco», «Test, non dimostrazioni»).

- **2026-11-05: impostazioni dei repository e README in inglese.** Il
  responsabile decide che solid-space e Tecnigrafo abbiano le stesse protezioni,
  salvo i controlli di stato che differiscono (Qt, verifica):
  1. si unisce solo con squash; il ruleset di `main` richiede i controlli di
     stato, una pull request senza approvazioni obbligatorie e la cronologia
     lineare, e l'amministratore lo aggira solo tramite pull request, non con un
     push diretto; un ruleset sui tag `v*` vieta di cancellarli o spostarli,
     senza eccezioni;
  2. segnalazione privata delle vulnerabilità e avvisi Dependabot attivi (non gli
     aggiornamenti automatici dei sottomoduli, fissati di proposito); la scheda
     del repository ha descrizione e topic;
  3. il README si apre con un paragrafo in inglese: eccezione alla regola
     «documenti in italiano», limitata a quel paragrafo.

  Le impostazioni di GitHub le applica il responsabile; l'elenco dei controlli
  obbligatori resta quello di `docs/MANUTENZIONE.md` di Tecnigrafo, da
  aggiornare con le regole nuove.

- **2026-11-05: runner di Windows e macOS.** Il responsabile decide che i
  runner di Windows e macOS restano `windows-latest` e `macos-latest`, non
  fissati a `windows-2022` e `macos-15`: il codice è scritto per le immagini
  attuali e su quelle precedenti la CI fallisce (prova nella pull request #199,
  chiusa senza unire). Se una migrazione delle immagini rende rossa la CI, si
  corregge il codice o si fissa l'immagine con una nuova decisione. Registrata
  nell'[ADR 0006](adr/0006-build-ci-e-sottomoduli.md), riga **Corretto:**.

- **2026-11-05: runner fissati alle immagini più recenti.** Il responsabile
  corregge la decisione precedente sui runner: Windows e macOS non restano su
  `latest` ma sono fissati a `windows-2025-vs2026` e `macos-26`, le più recenti,
  così il compilatore cambia solo quando lo decide lui. Linux resta
  `ubuntu-24.04`. L'allineamento di Tecnigrafo alle stesse immagini è una
  decisione di quel repository. Nell'[ADR 0006](adr/0006-build-ci-e-sottomoduli.md),
  seconda riga **Corretto:**.

- **2026-11-07: la pausa tra le tappe e le decisioni della pausa dopo la 0.2.**
  Il responsabile decide, nella pausa dopo la 0.2 di solid-space e la 0.7 di
  Tecnigrafo (in Tecnigrafo la decisione gemella, con la parte che riguarda
  solo quel progetto: interfaccia, ambienti, idee). Qui vale questo:
  - **La pausa tra le tappe.** Chiuse le tappe, con tutto fermo, il
    responsabile decide le idee aperte, le proposte di metodo e le correzioni
    dei documenti; una pull request di soli documenti per repository le
    applica; solo dopo si apre la tappa successiva. La pull request di chiusura
    non le decide ([ROADMAP.md](ROADMAP.md), "Chiudere una tappa";
    [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), sezione 8).
  - **Proposte di metodo** (#169): si applicano tutte, con lo stesso testo di
    Tecnigrafo, perché gli agenti di solid-space leggono solo i documenti di
    solid-space:
    - una dipendenza da una pull request si scrive come la issue che quella
      pull request chiude (LAVORO-IN-PARALLELO.md, sezione 1);
    - prefissi `PS`/`RS`/`CS` per solid-space e `PT`/`RT`/`CT` per Tecnigrafo,
      dalla tappa che corrisponde alla 0.8 di Tecnigrafo, senza rinominare
      l'esistente (LAVORO-IN-PARALLELO.md, "Come leggere i riferimenti");
    - prima di fermarsi per un dubbio anche chi realizza cerca le regole
      esistenti ([AGENTS.md](../AGENTS.md), "Quando fermarsi");
    - chi rivede usa un modello diverso dall'autore, e chi scrive i riferimenti
      un modello diverso da chi realizza; pull request e verbali dicono il
      modello (AGENTS.md, "Commit e pull request"; LAVORO-IN-PARALLELO.md,
      "Chi fa cosa" e sezione 6; [agenti/revisione.md](agenti/revisione.md));
    - i riferimenti delicati (curve parallele, raccordi, intersezioni) a un
      agente di fascia forte; a Gemini 3.8 Flash solo i riferimenti ordinari
      (LAVORO-IN-PARALLELO.md, "Modello e impegno");
    - chi trova riferimenti che gli sembrano sbagliati li guarda tutti e si
      ferma una volta sola, con un solo commento
      ([agenti/pacchetto.md](agenti/pacchetto.md));
    - **«Symmetric» di `intersection.hpp` si tiene**, senza modifiche:
      costa quasi niente, il corpus la controlla con gli argomenti scambiati e
      l'[ADR 0013](adr/0013-esatto-dove-serve.md) la lascia (valutazione nella
      #169);
    - il commit di solid-space a cui punta Tecnigrafo lo scrive e lo
      controlla Tecnigrafo, in sola lettura su questo repository;
      `scripts/ci-attendi.sh` qui filtra già su `ci.yml`.
  - **Immagini della CI.** Restano `windows-2025-vs2026` e `macos-26`, con
    Linux `ubuntu-24.04` (decisione del 2026-11-05 sui runner fissati alle
    immagini più recenti, che supera quella su `latest`): ora valgono anche per
    Tecnigrafo.
  - **Lavori che toccano solid-space** dalla tappa 0.7.5 di Tecnigrafo
    ([scheda](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/tappe/0.7.5-correzione-di-rotta.md),
    sezione 5): `actions/checkout` allineato a quello di Tecnigrafo (qui
    `@v4`, là `@v5`); il controllo incrociato simmetrico con Tecnigrafo
    (`tecnigrafo-core.yml` e il suo gemello); i prefissi nuovi in
    `tests/corpus/valida_corpus.py`; la riga del modello in
    `.github/pull_request_template.md`. Non sono richieste e non portano
    contratto: si fanno **fuori tappa**, come la #202, senza una tappa
    corrispondente. Interfaccia, ambienti e documenti multipli della stessa tappa
    non riguardano solid-space.
  - **Documenti da sistemare.** La #192 è vuota: si chiude senza correzioni.
  - **Una chat su due repository.** Per questa pausa il responsabile ha
    autorizzato la chat di Tecnigrafo a scrivere anche qui (commenti, chiusura
    di issue, questa pull request), in deroga ad [AGENTS.md](../AGENTS.md),
    "Dove puoi scrivere", che non cambia.
- **2026-11-11 — La pausa dopo la 0.7.5 di Tecnigrafo.** Nella chat del
  2026-11-11, dopo l'analisi delle issue aperte dei due repository (qui non ce
  n'erano), il responsabile decide per tutti e due i progetti; le voci comuni
  hanno lo stesso testo di
  [DECISIONI.md di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/DECISIONI.md):
  - **Regole dei pacchetti medi** (Matleyx78/tecnigrafo#442, approvate il
    2026-11-10): valgono anche qui. La misura conta il codice (al massimo una
    quindicina di file e circa 600 righe; test, documenti e casi non contano);
    un pacchetto con meno di circa 150 righe si unisce a un vicino, salvo che
    sia un'unità che si verifica da sola; si divide solo per un motivo scritto
    nel piano; la fascia forte va a chi prende decisioni delicate, e il codice
    che traduce decisioni già scritte e coperte da riferimenti forti è medio,
    con una revisione mirata; ogni `RN` al suo `PN`, con blocchi a lettera
    dove servono casi delicati e ordinari
    ([LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), «Pacchetti leggeri» e
    «Modello e impegno»; [tappe/0000-modello.md](tappe/0000-modello.md);
    [tappe/0000-pacchetto.md](tappe/0000-pacchetto.md)).
  - **Agenti**: dal 19 novembre Gemini (3.8 Flash e 4 Argon) e Copilot non ci
    sono più, e gli agenti sono Claude e Codex. Ogni pacchetto fa un giro a
    tre: un agente scrive i riferimenti, l'altro realizza il pacchetto, e chi
    ha scritto i riferimenti rivede la pull request (Codex, Claude, Codex
    oppure Claude, Codex, Claude). Riferimenti e revisioni si possono fare a
    lotti; la pull request di chiusura della tappa passa a Codex. Le etichette
    `agente:gemini`, `agente:gemini-argon` e `agente:copilot` restano, ma non
    si assegnano.
  - **Funzioni trigonometriche** (Matleyx78/tecnigrafo#620): Tecnigrafo usa
    quelle di `robust`, scritte senza librerie esterne; `tan`, `acos` e
    `hypot`, che ancora mancano, arriveranno come richiesta con il piano della
    0.8 di Tecnigrafo.
  - **Una chat su due repository.** Per questa pausa il responsabile ha
    autorizzato la chat di Tecnigrafo a scrivere anche qui (questa pull
    request), in deroga ad [AGENTS.md](../AGENTS.md), "Dove puoi scrivere",
    che non cambia.
- **2026-11-12 — Correzioni del contratto della tappa 0.3.** Dopo la revisione
  [#222](https://github.com/Matleyx78/solid-space/issues/222), il responsabile
  decide:
  - `detectBoundary` collega gli estremi con la M delle curve (#223).
    Prolunga dal lato uscente fino al primo punto comune, tangenze comprese,
    se è entro epsilon (#224–#226). Le isole della faccia scelta comprendono
    quelle che toccano il contorno (#227). La forma `Circle` richiede un
    giro intero accreditato alla stessa curva circolare intera (#228).
    [ADR 0014](adr/0014-contorno-e-isole-di-una-regione.md).
  - `clipToRegion` restituisce due liste indipendenti per ospite (#229).
    L'ordine esatto è garantito all'interno di ciascuna lista.
    [ADR 0015](adr/0015-parti-di-una-curva-dentro-una-regione.md).
  - Il quoziente `a / hypot(a, b)` soddisfa la precondizione di `acos` per
    un vettore non nullo nel dominio di `hypot` (#230). Il chiamante gestisce
    il vettore nullo prima di dividere, riconoscibile da `hypot` uguale a +0.
    [ADR 0016](adr/0016-tangente-arcocoseno-e-lunghezza-deterministici.md).

  La [scheda CS](tappe/0.3/CS-contratto.md) registra la modifica per il piano
  della 0.3.

- **2026-11-12 — Correzioni dopo la revisione della #231.** Il responsabile
  sceglie la prima alternativa nella [#232](https://github.com/Matleyx78/solid-space/issues/232#issuecomment-6815626098):
  nei passi 2, 3 e 4 di `detectBoundary` la M è quella della curva data,
  anche per un `Arc` convertito, e il prolungamento non la cambia. Nel passo
  4 contano anche le coordinate del punto scelto. La stessa curva conserva
  così la stessa scala nei passi che usano la regola, come deciso nella #223.
  Il [via libera nella #231](https://github.com/Matleyx78/solid-space/pull/231#issuecomment-6815626390)
  autorizza a restringere l’ultima frase del passo 6 ai gruppi diversi
  da quello del contorno, applicando la #227.
  Aggiornati [ADR 0014](adr/0014-contorno-e-isole-di-una-regione.md) e
  [scheda CS](tappe/0.3/CS-contratto.md), con la voce da riportare nel piano.

- **2026-11-14 — Inizio di un ospite chiuso in `clipToRegion`.** Il responsabile
  sceglie la prima alternativa nella [#286](https://github.com/Matleyx78/solid-space/issues/286#issuecomment-6877270178):
  su un ospite chiuso (cerchio, arco di un giro intero) l'estremo di un tratto
  all'inizio del giro è `atStart` con stazione 0, anche per un `Circle`, dove
  `intersect()` dà `inside`; il ritorno all'inizio resta `atEnd`. La
  convenzione di `intersect()` non cambia e i riferimenti di RS5a restano
  validi. Aggiornati `clipping.hpp` (`StretchEnd::onHost`) e
  [ADR 0015](adr/0015-parti-di-una-curva-dentro-una-regione.md), punto 5.

- **2026-11-15 — Catena degli agenti.** Dopo le prove nel repository
  [Matleyx78/prova-orchestratore](https://github.com/Matleyx78/prova-orchestratore)
  e i piloti in Tecnigrafo, il responsabile porta qui la catena degli agenti
  di Tecnigrafo ([ADR 0053 di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/adr/0053-catena-degli-agenti.md)),
  in via eccezionale a tappa aperta invece che nella pausa dopo la 0.3 (regola
  del 2026-11-07), perché la ritiene molto più veloce del metodo attuale: un
  lavoro si avvia con un solo commento, gli agenti si passano il lavoro con
  `scripts/passa.sh` e `scripts/avvia.sh`, la revisione va a giri con le
  classi [bloccante], [decisione], [fascia] e [facoltativa], le decisioni si
  scrivono sempre in una issue, la issue di un buco nel contratto è anche il
  posto della decisione e la sua correzione fa ripartire il pacchetto, il
  merge avvia le issue di `Avvia dopo il merge: #N` e una sentinella mette
  `ferma` sulle catene senza movimento da 60 minuti. Il lavoro a lotti non
  c'è più. Gli ambienti degli agenti nella catena li decide il responsabile.
  Solo lui avvia gli agenti.
  [ADR 0018](adr/0018-catena-degli-agenti.md); [agenti/catena.md](agenti/catena.md).

- **2026-11-15 — La riga per riprendere porta le regole della catena.** Nella
  prima decisione della catena (PS7, #250, correzione dei riferimenti di RS7a,
  #247) Codex ha ricevuto una riga con solo il dato da applicare: ha corretto i
  casi ma non ha preso in carico né pubblicato il ramo, e ha lasciato la pull
  request preparata nel suo ambiente. Da qui la riga da copiare, quando chiede
  di cambiare dei file, finisce sempre con la frase che rimanda ad AGENTS.md e
  a catena.md e chiede `git push` e `gh pr create`, come il commento di avvio
  ([agenti/catena.md](agenti/catena.md), "Fermarsi per una decisione").
- **2026-11-15 — Solo indirizzi noreply nei commit.** In Tecnigrafo alcuni
  commit scritti da agenti portavano come autore l'indirizzo personale del
  responsabile, preso dall'account dello strumento; lo squash and merge di
  GitHub lo ha copiato in una riga `Co-authored-by` del commit su `main`, dove
  resta pubblico. In solid-space non è successo, ma gli strumenti sono gli
  stessi. Il responsabile decide, come in Tecnigrafo (sua decisione dello
  stesso giorno e pacchetto fuori tappa F10): autore, committer e righe
  `Co-authored-by` di ogni commit usano solo indirizzi noreply
  ([AGENTS.md](../AGENTS.md), "Commit e pull request"), e il job «Commit
  addresses» della CI, con `scripts/indirizzi_commit.py` preso da Tecnigrafo,
  fa fallire una pull request con un commit firmato da un indirizzo diverso.
  Questa decisione autorizza la modifica a `.github/workflows/ci.yml`.
- **2026-11-21 — Le proposte di metodo della pausa dopo la 0.3.** Il
  responsabile ha deciso il 19 novembre, in
  [Matleyx78/tecnigrafo#764](https://github.com/Matleyx78/tecnigrafo/issues/764),
  le proposte nate nelle tappe 0.8 di Tecnigrafo e 0.3 di solid-space
  ([#301](https://github.com/Matleyx78/solid-space/issues/301)); il 21 novembre
  ha aggiunto la regola del sottomodulo al tag. Le voci comuni hanno lo stesso
  testo di Tecnigrafo, adattato a questo repository:
  - *Analisi di una CI rossa*: passata direttamente all'esecutore quando causa
    e correzione stanno solo nei file del pacchetto e la strada è una sola, con
    una riga di motivo; fermata sempre alla seconda analisi
    ([agenti/catena.md](agenti/catena.md));
  - *Preparazione della tappa*: prova a secco dei riferimenti sul corpus, con
    la riga delle risposte condivise verso Tecnigrafo; onda 0; trasversali in
    testa; fino a 8 catene in parallelo; revisione del piano dell'altro agente
    in un solo giro, con sei punti, dove le regole numeriche sono quelle del
    contratto (ADR 0013 e intestazioni) e non un documento a parte
    ([LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), "Preparare il piano";
    [tappe/0000-pacchetto.md](tappe/0000-pacchetto.md);
    [tappe/0000-modello.md](tappe/0000-modello.md), sezione 6;
    [agenti/revisione.md](agenti/revisione.md), "Revisione del piano");
  - *Dimensione*: un pacchetto che estende il corpus o il validatore a più di
    due tipi nuovi si divide ([LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md),
    "Modello e impegno");
  - *Autoprove*: gli script in Python e in shell raccolgono e stampano tutti i
    controlli falliti prima di uscire ([agenti/comandi.md](agenti/comandi.md));
  - *Sottomodulo al tag*: alla chiusura di una tappa, la pull request di
    chiusura della tappa gemella di Tecnigrafo porta il sottomodulo al tag
    appena pubblicato ([ROADMAP.md](ROADMAP.md), "Chiudere una tappa").

  Il codice e la CI (`RELAY_PAT` nei push di Claude, `action_required` in
  `scripts/ci-attendi.sh`, issue automatica «main rosso») arrivano in una pull
  request a parte. Queste pull request le scrive la chat del progetto che
  lavora su Tecnigrafo, autorizzata dal responsabile il 21 novembre per questa
  pausa, seguendo l'AGENTS.md di questo repository.
- **2026-11-21 — Codice e CI della pausa dopo la 0.3.** Come in Tecnigrafo
  (decisioni del 19 novembre in
  [Matleyx78/tecnigrafo#764](https://github.com/Matleyx78/tecnigrafo/issues/764),
  gruppo 2): `claude.yml` passa `RELAY_PAT` anche all'azione, così i push di
  Claude partono come quelli del responsabile; `scripts/ci-attendi.sh`
  riconosce `action_required`, scrive una volta «CI da approvare» nella pull
  request e dopo 20 minuti esce con 6; `.github/workflows/main-rosso.yml` apre
  e chiude la issue «main rosso». Le fermate per approvazione e per `main`
  rosso sono senza `decisione` ([AGENTS.md](../AGENTS.md), «Quando fermarsi»;
  [agenti/catena.md](agenti/catena.md), «Fermate senza decisione»). Il
  workflow a sé per «Submodule pointer» riguarda solo Tecnigrafo. Questa
  decisione autorizza le modifiche a `.github/workflows/`.
- **2026-11-23 — Prestazioni della 0.3: cinque pacchetti fuori tappa.** Dopo
  l'analisi del banco nella
  [#304](https://github.com/Matleyx78/solid-space/issues/304) (ogni decisione
  passa dall'aritmetica esatta senza filtro, e `clipToRegion` ripassa tutti i
  pezzi della regione a ogni taglio), il responsabile decide in chat:
  - il lavoro si fa in cinque pacchetti fuori tappa, in quest'ordine, uno
    dopo l'altro: `clipToRegion` con scatole e fasce (FS1), filtro in virgola
    mobile sui segni esatti (FS2), `detectBoundary` (FS3), intersezioni
    dell'ellisse (FS4), `nestContours` (FS5); piano e schede in
    [tappe/0.3-prestazioni.md](tappe/0.3-prestazioni.md), issue #307–#311;
  - ordinamenti, fasce e scatole sono codice nostro e **non chiedono un ADR**:
    gli ADR 0014 e 0015, punto 9, li prevedono già, e gli ADR 0010 e 0017
    prevedono il filtro;
  - **niente thread** (e niente GPU) in questo lavoro;
  - gli obiettivi sono **quelli degli ADR**, punto 9, misurati con il banco sul
    computer del responsabile; non si aspetta una misura di `-HATCH` in
    Tecnigrafo;
  - **Tecnigrafo non deve accorgersene**: firme, contratto, decisioni e
    coordinate restano identici bit per bit, anche per i punti delle
    intersezioni dell'ellisse (il modo di arrotondarli non cambia, a costo di
    un guadagno minore). La prova è `risultati.txt` del corpus, uguale byte
    per byte prima e dopo.

  I pacchetti li realizza Claude e li rivede Codex; non hanno riferimenti,
  perché il comportamento non cambia. Il prefisso `FS` (fuori tappa,
  solid-space) e la cartella `docs/tappe/0.3-prestazioni/` valgono per questo
  lavoro.
- **2026-11-26 — Anche i push di Claude dalla shell con `RELAY_PAT`.**
  Corregge la voce del 2026-11-21, «Codice e CI della pausa dopo la 0.3»:
  `github_token` dell'azione vale solo per ciò che l'azione pubblica da sé,
  mentre un `git push` dalla shell di Claude usa le credenziali che
  `actions/checkout` lascia in git, cioè quelle del token del job, e parte come
  `github-actions[bot]`. Il 2026-11-25 la CI della
  [#317](https://github.com/Matleyx78/solid-space/pull/317) (commit `e6a9f6a`,
  esecuzione 45657038446) è rimasta in `action_required` per questo. Il
  responsabile decide in chat, in via eccezionale a tappa aperta, di portare
  qui la correzione F13 di Tecnigrafo (voce del 2026-11-25, «Anche i push di
  Claude dalla shell con `RELAY_PAT` (Catena 11)», nel
  [registro di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/DECISIONI.md);
  [Matleyx78/tecnigrafo#1047](https://github.com/Matleyx78/tecnigrafo/issues/1047)):
  in `.github/workflows/claude.yml` anche il checkout riceve `RELAY_PAT`
  ([#318](https://github.com/Matleyx78/solid-space/issues/318)). Questa
  decisione autorizza la modifica a `.github/workflows/claude.yml`.
- **2026-11-26 — Comandi lunghi di Claude in primo piano.** Nella catena,
  Claude Code sposta in background i comandi che superano il timeout
  predefinito di 2 minuti (`scripts/controlla.sh`, `scripts/ci-attendi.sh`),
  e in modalità non interattiva la shell in background ha solo pochi secondi
  dopo l'ultimo turno. Il 2026-11-25 la sessione delle correzioni della
  [#317](https://github.com/Matleyx78/solid-space/pull/317) (esecuzione
  45655031264) è finita 13 secondi dopo il «CI da approvare» di
  `scripts/ci-attendi.sh`, senza nota di fermata, con `AA-Presa in carico`
  rimasta e senza passaggio al revisore. Il responsabile decide in chat di
  portare qui il blocco `settings` che Tecnigrafo ha in `claude.yml` dal
  2026-11-15 ([Matleyx78/tecnigrafo#673](https://github.com/Matleyx78/tecnigrafo/issues/673),
  [Matleyx78/tecnigrafo#674](https://github.com/Matleyx78/tecnigrafo/issues/674)):
  timeout dei comandi a 10 minuti e niente comandi in background
  ([#320](https://github.com/Matleyx78/solid-space/issues/320)). Questa
  decisione autorizza la modifica a `.github/workflows/claude.yml`.
- **2026-11-28 — Proposte di metodo della 0.8.1.** Il responsabile ha deciso
  le proposte della
  [Matleyx78/tecnigrafo#991](https://github.com/Matleyx78/tecnigrafo/issues/991)
  il 22 e il 28 novembre (voce dello stesso nome nel
  [registro di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/DECISIONI.md)).
  Le voci comuni hanno lo stesso testo di Tecnigrafo, adattato a questo
  repository, e come il 2026-11-21 arrivano in una pull request di soli
  documenti e in una di codice e CI. In questa:
  - **Catena 1:** il passaggio finale di [agenti/catena.md](agenti/catena.md)
    vale per ogni agente, avviato da un commento o dalla chat
    ([AGENTS.md](../AGENTS.md), "Quando fermarsi" e la riga della tabella per
    catena.md). La frase di avvio dalla chat è una sola, nella guida comune
    (A2a, «Avvio dalla chat»);
  - **Catena 5:** correggere «impegno non noto» prima del merge è
    facoltativo; la regola è nella guida comune (A2), e quella per gli agenti
    non cambia ([agenti/catena.md](agenti/catena.md), «modello e impegno non
    noti»).

  Nella pull request di codice e CI, con i documenti che descrivono script e
  workflow: **Catena 2** (la sentinella fa il passaggio mancante quando è
  certo), **Catena 4** (smistamento delle [decisione] da parte dell'altro
  agente), **Catena 9** (`ci-attendi.sh` riconosce una pull request in
  conflitto), **Catena 10** (timeout e nuovi tentativi sui passi apt, tetto di
  90 minuti sui job) e, della **Catena 12**, i workflow rossi diversi dalla CI
  mostrati da `ci-errori.sh` (la CI la sceglie già; le righe `INVALID:` qui
  non ci sono). La Catena 16 qui non vale, perché non c'è l'oracolo ezdxf;
  la Catena 3 sta solo nella guida comune; le Catena 6, 7, 13, 14, 15, 17 e
  il primo passaggio sulle interfacce delle schede il responsabile non le ha
  chieste per solid-space. Queste pull request le
  scrive una chat che lavora su solid-space, su indicazione del responsabile
  del 28 novembre. Questa decisione autorizza le modifiche a
  `.github/workflows/` e la riga **Corretto:** dell'ADR 0018 (punti 4 e 8)
  della pull request di codice e CI.

- **2026-12-01 — Correzioni del contratto della tappa 0.4.** Dopo la revisione
  [#333](https://github.com/Matleyx78/solid-space/issues/333), il responsabile
  decide ([commento nella #333](https://github.com/Matleyx78/solid-space/issues/333#issuecomment-7325170650)):
  - **Ingressi fuori dall'uso reale.** Vale anche in solid-space la regola di
    Tecnigrafo del 2026-11-12 (voce dello stesso nome nel
    [registro di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/DECISIONI.md)):
    un ingresso fuori da ogni uso reale non è un buco visibile. Basta che la
    funzione non si arresti; poi fascia dichiarata o diagnosi sul dato
    responsabile, la scelta più semplice, scritta nell'intestazione e fissata
    da un test. La regola è in [CONTRATTI.md](CONTRATTI.md), «Buchi visibili e
    no». Con questa regola si chiudono #337, #338, #340, #341, #345, #349,
    #353, #356, #357, #360 e #364, con la scelta più semplice scritta nelle
    intestazioni.
  - `onSameEllipse` confronta con `<=` anche nel caso quasi circolare (#346):
    l'[ADR 0021](adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md),
    punto 8, si allinea all'intestazione.
  - Per #335, #336, #339, #342, #343, #344, #347, #348, #350, #351, #352,
    #354, #355, #358, #359, #361, #362 e #363 vale la scelta consigliata
    nella issue. #350 cambia una dichiarazione: `tangentsFrom` e
    `perpendicularFeet` di `any_tangency.hpp` restituiscono
    `SplineSolutions`, con i punti isolati e i tratti di soluzioni.

  Aggiornati `spline.hpp`, `arc_length.hpp`, `any_curve.hpp`,
  `free_offset.hpp`, `any_tangency.hpp`, `spline_fit.hpp`, gli
  [ADR 0019](adr/0019-spline-nel-piano.md),
  [0020](adr/0020-lunghezza-ellisse-e-spline.md),
  [0021](adr/0021-intersezioni-e-tagli-con-ellissi-e-spline.md),
  [0022](adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md) e
  [0023](adr/0023-spline-per-punti-di-passaggio.md) (riga **Corretto:**) e la
  prova delle firme `tests/geom2d/any_curve_contract_test.cpp`. Il piano
  della 0.4 e le schede dei pacchetti non sono ancora scritti: le modifiche
  entrano nel piano quando si apre la tappa.

- **2026-12-02 — Piano della tappa 0.4.** Nella pull request del piano della
  tappa 0.4 ([#366](https://github.com/Matleyx78/solid-space/pull/366)) il
  responsabile approva in chat tre scelte del piano:
  - **RS0**, un pacchetto di riferimenti senza casi che registra in
    `tests/corpus/sorgenti.json` ed `esterni/` tutti i file di AutoCAD della
    tappa: eccezione, per questa tappa, a «ogni RN al suo PN»
    ([LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), «Pacchetti leggeri»),
    perché `sorgenti.json` è un file comune e senza RS0 i blocchi con i DXF
    sarebbero in catena;
  - `autocad-curve-modifica-3` (dxf-test-file `4f71919`, pubblicato per la
    0.8.2 di Tecnigrafo) fra le fonti, per RS10b e RS13b: i file di prova sono
    del progetto, e si usano dove servono a solid-space;
  - PS5 (`fitSpline` e `kinkSpline`) impegnativo e a Claude, perché il metodo
    con la tolleranza diversa da 0 è nostro (D3 di Tecnigrafo).

- **2026-12-02 — `joinToSpline` con la catena che si chiude.** Nella revisione
  del piano della tappa 0.4 ([#366](https://github.com/Matleyx78/solid-space/pull/366),
  [decisione] del verbale di Codex) il responsabile sceglie la strada A: la
  spline «aperta anche quando la catena si chiude» dell'[ADR
  0023](adr/0023-spline-per-punti-di-passaggio.md), punto 6, è aperta nella
  scrittura del DXF (non periodica, senza il segnale di chiusa), come in
  AutoCAD; per il kernel, con il primo e l'ultimo punto uguali, è una spline
  chiusa (`isClosed`, nessuna semiretta, `part` attraverso l'inizio), come VE
  di `autocad-spline-vertici` nell'[ADR 0019](adr/0019-spline-nel-piano.md).
  Scartate: rifiutare la catena che si chiude (AutoCAD la accetta) e un
  segnale di apertura in `Spline` (cambierebbe un tipo del contratto già
  rivisto). Che cosa fanno i comandi su quella spline lo decide Tecnigrafo.
  Questa decisione autorizza la correzione del commento di `joinToSpline` in
  `spline_fit.hpp` e la riga **Corretto:** dell'ADR 0023; la correzione si
  rivede con la lista di [CONTRATTI.md](CONTRATTI.md) prima del merge.

- **2026-12-03 — I raccordi di AutoCAD che non seguono `fillet`.** Per la
  [issue #431](https://github.com/Matleyx78/solid-space/issues/431) il
  responsabile sceglie la strada (a): il contratto di `any_tangency.hpp` non
  cambia. Nei cinque raccordi F2 e F4 di `autocad-curve-modifica` e F2, F4 e
  F5 di `autocad-curve-modifica-2` i riferimenti scrivono il risultato del
  contratto e citano nella provenienza il diverso cerchio di AutoCAD; solo per
  F1 del primo file e F1, F3 e F6 del secondo l'arco e le curve tagliate del
  file sono la verità. L'[ADR 0022](adr/0022-tangenti-parallele-e-raccordi-con-ellissi-e-spline.md),
  «Valutazione», registra i cinque centri e corregge la precedente valutazione
  di F4: la regola del lato locale non dà l'arco `CE` di AutoCAD.

- **2026-12-04 — Centro e arco dei raccordi del contratto.** Per la
  [issue #450](https://github.com/Matleyx78/solid-space/issues/450) il
  responsabile sceglie la strada (a): il contratto di `any_tangency.hpp` non
  cambia. Il centro del contratto per F2 di `autocad-curve-modifica` è
  (158,7210119293; 339,9922970861), il candidato scelto da
  `tangentCircleNear()`. F1 di `autocad-curve-modifica-2` scrive il cerchio di
  AutoCAD con l'arco corto del contratto di 154,55°, da 209,39° a 3,95°; solo
  AutoCAD tiene la spline dall'inizio e usa l'arco lungo di 205,45°.

- **2026-12-04 — `part` di una chiusa razionale attraverso la cucitura.** Per
  la [issue #444](https://github.com/Matleyx78/solid-space/issues/444) il
  responsabile sceglie la strada consigliata: quando il tratto di una spline
  chiusa razionale passa dall'inizio, `part` dà `outOfDomain` sulla seconda
  posizione (ingresso 2) se i pesi dei due tratti agganciati, scalati per
  condividere un solo peso alla cucitura, superano `kMaxSplineWeightRatio`; la
  cucitura resta un nodo di molteplicità pari al grado. Esempio: grado 1, nodi
  `[0,0,1,2,3,4,4]`, pesi `[1,2048,1,1,2048]`, da `{inside, 3}` a
  `{inside, 1}`: i pesi esatti sono proporzionali a `[1,2048,4194304]`, con
  rapporto `2^22`. Scartata: raddoppiare il controllo di cucitura con pesi
  indipendenti (nodo di molteplicità grado + 1), che cambierebbe nodi e numero
  dei controlli. La decisione autorizza la correzione del commento di `part` in
  `spline.hpp`, la riga **Corretto:** e il punto 7 dell'[ADR
  0019](adr/0019-spline-nel-piano.md), la scheda di
  [PS10](tappe/0.4/PS10-pezzi-nodo-grado.md) (la diagnosi e un test richiesto
  con l'esempio, perché RS10a è chiusa) e una riga in «Modifiche al piano» della
  [tappa 0.4](tappe/0.4-spline-e-curve-libere.md); la correzione si rivede con
  la lista di [CONTRATTI.md](CONTRATTI.md) prima del merge.

- **2026-12-05 — Claude lavora solo con Opus.** Eccezione a tappa aperta,
  dichiarata dal responsabile dopo l'arresto di RS16b
  ([#407](https://github.com/Matleyx78/solid-space/issues/407)): avviato due
  volte da `scripts/avvia.sh` con Haiku, perché la fascia leggera del piano lo
  indicava, si è fermato senza scrivere i riferimenti. In solid-space e in
  Tecnigrafo Claude lavora solo con Opus 5.5, in ogni fascia; la fascia e il
  piano scelgono solo l'impegno. Nella tabella di
  [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), «Modello e impegno»,
  leggero diventa Opus 5.5 basso per Claude; `scripts/avvia.sh` scrive sempre
  `[modello: opus]` e `.github/workflows/claude.yml` usa sempre Opus, qualunque
  modello citi il commento. Codex non cambia. Nel piano della
  [tappa 0.4](tappe/0.4-spline-e-curve-libere.md) cambiano «Fasce e modelli» e
  la riga di RS16b, che passa a forte e impegno alto. La stessa decisione è
  nel `DECISIONI.md` di Tecnigrafo.
- **2026-12-05 — `AAA-UNISCI` anche in solid-space (Catena 6).** Il comando
  di merge del responsabile di Tecnigrafo arriva anche qui, come **eccezione a
  tappa aperta** ([#461](https://github.com/Matleyx78/solid-space/issues/461);
  parte «Catena 6» della proposta nella
  [#443](https://github.com/Matleyx78/solid-space/issues/443), dove resta la
  Catena 7): `.github/workflows/unisci.yml` e `scripts/unisci.py`, adattati
  da Tecnigrafo, e la regola in [AGENTS.md](../AGENTS.md) che gli agenti non
  mettono né tolgono mai l'etichetta. Si porta **già corretto**, con le
  quattro correzioni decise lo stesso giorno in Tecnigrafo
  ([tecnigrafo#1159](https://github.com/Matleyx78/tecnigrafo/issues/1159)):
  coda delle etichette (filtro e concorrenza sul job, coda alla fine di ogni
  esecuzione, un'esecuzione ogni ora), pull request che corregge `main` con
  «main rosso» aperta (passa se cita la issue, dopo l'aggiornamento con
  `main`), attesa di tutti i controlli dopo l'aggiornamento, pacchetto
  riconosciuto anche dalla issue collegata. Qui la correzione del contratto
  («Revisione del contratto: da fare») chiede il «Verbale della revisione del
  contratto». La sentinella non conta il job *unisci* fra i controlli di una
  pull request e guarda solo l'ultima esecuzione di ogni controllo, come in
  Tecnigrafo. La guida è quella comune di Tecnigrafo (A3). Il responsabile ha
  permesso, per questo, di scrivere in solid-space dalla chat di Tecnigrafo in
  cui si è analizzato il problema. Questa pull request si unisce a mano.

- **2026-12-06 — `elevateDegree` con pesi fuori dal dominio.** Per la
  [issue #464](https://github.com/Matleyx78/solid-space/issues/464) il
  responsabile sceglie la strada 1: i nodi del risultato restano quelli della
  [#339](https://github.com/Matleyx78/solid-space/issues/339), e
  `elevateDegree` dà `outOfDomain` sul grado nuovo (ingresso 1) quando i pesi
  esatti della rappresentazione omogenea dell'elevazione classica su quei nodi
  (calcolata senza arrotondare e senza fattore comune: per i punti di
  controllo usati i coefficienti del denominatore sulle funzioni di base del
  grado nuovo, per quelli non usati di un estremo con il nodo ripetuto più di
  grado + 1 volte i pesi della spline, #335) non sono tutti maggiori di zero,
  o il più grande supera `kMaxSplineWeightRatio` volte il più piccolo. Questi
  valori esatti decidono soltanto le diagnosi: i campi della spline
  restituita restano costruzioni arrotondate, con i pesi a meno di un fattore
  comune positivo, e promettono l'errore sui punti e i controlli dei dati
  (giro 1 della revisione); i punti di controllo non usati sono quelli della
  spline bit per bit, e la scheda di PS10 prova con un test che restano e che
  il loro peso conta nelle diagnosi (giro 2). Esempio: grado 3, nodi `[0,1,2,3,4,5,6,7,8,9]`, controlli
  `[(0,0),(1,2),(2,-1),(3,1),(4,-2),(5,1)]`, pesi `[1,1,32,32,1,1]`, al grado 4:
  pesi esatti `[-7/24, 43/12, 33/2, 353/12, 32, 353/12, 33/2, 43/12, -7/24]`.
  Scartate: restituire la spline agganciata per questi ingressi (cambierebbe
  nodi, controlli e scrittura del DXF) e cercare un'altra rappresentazione
  razionale del grado nuovo (manca il criterio, e non è la sola elevazione
  classica). La correzione aggiunge, come scelta più semplice per un ingresso
  fuori dall'uso reale ([CONTRATTI.md](CONTRATTI.md), «Buchi visibili e no»),
  la stessa diagnosi per un punto di controllo del risultato oltre
  `kMaxCoordinate`, e la fascia delle due decisioni (ADR 0019, punto 4).
  La decisione autorizza la correzione del commento di `elevateDegree` in
  `spline.hpp`, la riga **Corretto:** e il punto 8 dell'[ADR
  0019](adr/0019-spline-nel-piano.md), la scheda di
  [PS10](tappe/0.4/PS10-pezzi-nodo-grado.md) (la diagnosi e i test richiesti
  con gli esempi, perché RS10a è chiusa), il punto 2 della lista di
  [CONTRATTI.md](CONTRATTI.md) e una riga in «Modifiche al piano» della
  [tappa 0.4](tappe/0.4-spline-e-curve-libere.md); la correzione si rivede con
  la lista di [CONTRATTI.md](CONTRATTI.md) prima del merge.

- **2026-12-07 — Pesi alle giunzioni di `joinToSpline`.** Per la
  [issue #468](https://github.com/Matleyx78/solid-space/issues/468), nata
  dalla lettura del contratto per PS12, il responsabile sceglie la strada A.
  Il commento di `joinToSpline` chiedeva insieme la curva dei pezzi, peso 1
  per le linee e le spline non razionali e un solo punto di controllo a ogni
  giunzione: una spline razionale con pesi diversi agli estremi fra due linee
  non può soddisfare le tre promesse. Ora i pesi di ogni pezzo sono riscalati
  da un fattore positivo suo, che non cambia la curva: il primo pezzo comincia
  con peso 1, ogni altro con il peso finale del precedente (il peso del
  controllo comune); le linee e le spline non razionali, con i pesi 1 prima
  della riscalatura, ricevono anch'esse il fattore. Restano la geometria, i
  nodi (salvo la traslazione o lo specchio già previsti), le giunzioni con il
  nodo ripetuto grado volte e un solo controllo, e `invalidValue` (ingresso 0)
  quando il rapporto dei pesi del risultato supera `kMaxSplineWeightRatio`.
  Esempio: il segmento (-1, 0)–(0, 0), la cubica con nodi
  `[0,0,0,0,1,1,1,1]`, controlli `[(0,0),(1,2),(2,2),(3,0)]` e pesi
  `[1,1,1,2]`, e il segmento (3, 0)–(4, 0) danno i pesi
  `[1,1,1,1,1,1,2,2,2,2]`; la stessa catena con ordine e versi invertiti dà
  `[1,1,1,1,1/2,1/2,1/2,1/2,1/2,1/2]`. Scartate: rifiutare le catene
  incompatibili con i pesi 1 (B, una limitazione nuova anche per piccoli dati)
  e più controlli alla giunzione o una riparametrizzazione non affine (C,
  cambierebbe molteplicità, numero dei controlli o nodi). La correzione
  aggiunge, come scelte più semplici per arrotondamenti che non cambiano la
  curva oltre l'errore (ADR 0013, punti 3 e 4), l'errore dei pesi
  (`kRelativeFitError` relativo, lo stesso dei casi di RS12a) e la fascia del
  rapporto dei pesi, decisa sui pesi esatti riscalati come per
  `elevateDegree` (#464). Nessun caso dei riferimenti cambia: in tutti i
  pesi agli estremi dei pezzi sono 1. La decisione autorizza la correzione del
  commento di `joinToSpline` in `spline_fit.hpp`, la riga **Corretto:** e il
  punto 6 dell'[ADR 0023](adr/0023-spline-per-punti-di-passaggio.md), la
  scheda di [PS12](tappe/0.4/PS12-unione-e-polilinea.md) (i test richiesti
  con l'esempio e il verso inverso, perché RS12a è chiusa) e una riga in
  «Modifiche al piano» della [tappa 0.4](tappe/0.4-spline-e-curve-libere.md);
  la correzione si rivede con la lista di [CONTRATTI.md](CONTRATTI.md) prima
  del merge.

- **2026-12-07 — Spline non agganciate in `joinToSpline`.** Per la
  [issue #475](https://github.com/Matleyx78/solid-space/issues/475), nata
  dalla rilettura del contratto per PS12 dopo #468, il responsabile sceglie la
  strada A. `Spline` ammette nodi non agganciati agli estremi (ADR 0019), e
  per una spline così il commento di `joinToSpline` chiedeva insieme la sua
  curva, i suoi nodi e i suoi pesi salvo un fattore comune e una giunzione con
  un solo controllo: le tre promesse non stanno insieme, perché l'aggancio
  cambia i pesi non solo di scala. Ora ogni spline della catena entra prima
  nella sua forma agganciata: la stessa curva sui nodi dell'intervallo utile
  `[u_p, u_n]`, con `u_p` e `u_n` ripetuti grado + 1 volte e i nodi interni
  con i loro valori e molteplicità, ottenuta in modo esatto inserendo `u_p` e
  `u_n` e scartando i nodi esterni, le copie in più degli estremi e i
  controlli che la curva non usa (#335). L'elevazione (`elevateDegree`), i
  nodi spostati, il riscalamento dei pesi di #468 e la razionalità valgono su
  questa forma; una spline invertita ha i nodi specchiati rispetto agli
  estremi dell'intervallo utile (`u` diventa `u_p + u_n - u`) e il primo pezzo,
  se è una spline, comincia dal suo `u_p`. Esempio: la cubica con nodi
  `[0,1,2,3,4,5,6,7]`, controlli `[(0,0),(6,0),(0,6),(11,2)]` e pesi
  `[1,1,1,2]` e il segmento (4, 4)–(5, 4) danno nodi
  `[3,3,3,3,4,4,4,5,5,5,5]`, controlli
  `[(4,1),(4,2),(2,4),(4,4),(13/3,4),(14/3,4),(5,4)]` e pesi
  `[1,1,1,7/6,7/6,7/6,7/6]`; ordine e versi invertiti danno nodi
  `[0,0,0,0,1,1,1,2,2,2,2]`, i controlli in ordine inverso e pesi
  `[1,1,1,1,6/7,6/7,6/7]`. Scartate: rifiutare le spline non agganciate
  (B, una limitazione nuova su dati validi ordinari) e conservare i dati
  grezzi cambiando le promesse sulla giunzione (C, servirebbe un'altra
  costruzione). Nessun caso dei riferimenti cambia. La decisione autorizza la
  correzione del commento di `joinToSpline` in `spline_fit.hpp`, la riga
  **Corretto:** e il punto 6 dell'[ADR
  0023](adr/0023-spline-per-punti-di-passaggio.md), la scheda di
  [PS12](tappe/0.4/PS12-unione-e-polilinea.md) (i test richiesti con
  l'esempio e il verso inverso) e una riga in «Modifiche al piano» della
  [tappa 0.4](tappe/0.4-spline-e-curve-libere.md); la correzione si rivede
  con la lista di [CONTRATTI.md](CONTRATTI.md) prima del merge.

- **2026-12-07 — Test e clang-tidy in parallelo nella CI.** Eccezione a tappa
  aperta, dichiarata dal responsabile: la CI di una pull request era arrivata
  a un'ora e mezza, e un job con ASan era stato interrotto al limite di 90
  minuti. `scripts/controlla.sh` eseguiva i test e clang-tidy uno alla volta;
  ora ne esegue uno per processore (`SS_JOBS` per cambiare il numero). Non
  cambia che cosa si controlla: stessi test, stessi file analizzati, stesse
  regole, e clang-tidy mostra gli errori di tutti i file invece di fermarsi al
  primo. I limiti di tempo scritti nei test restano gli stessi.

- **2026-12-08 — Due spline con un estremo in comune.** Per la
  [issue #486](https://github.com/Matleyx78/solid-space/issues/486), trovata
  valutando la #482, il responsabile sceglie che `intersect` di due spline dia
  **un punto** anche dove il contratto lascia il risultato libero: quando una
  spline non prolungata finisce nel punto comune, o le tangenti lì sono uguali.
  È la risposta che una spline dà già con un segmento, un arco o un arco
  d'ellisse. Il contatto è `crossing` con tangenti diverse e `touching` con la
  stessa tangente; un punto che sta su un tratto in comune non si ripete. Il
  contratto non cambia: la scelta la fissano i test di
  [PS20](tappe/0.4/PS20-spline-estremo-in-comune.md), non l'archivio dei casi.
  Dove le spline, come prese, si attraversano, il punto era già fissato da
  `any_curve.hpp`, e PS20 corregge il codice. La decisione autorizza RS20 (#487)
  e PS20 (#488) nella [tappa 0.4](tappe/0.4-spline-e-curve-libere.md).

- **2026-12-08 — `corpus_generator_tests` non esegue più l'archivio.** Eccezione
  a tappa aperta, dichiarata dal responsabile: il job con ASan della pull request
  #480 è fallito due volte di fila perché quel test ha superato il suo limite di
  tempo. Per provare gli argomenti di `solid_space_corpus_test` eseguiva tre
  volte l'intero archivio dei casi, che cresce a ogni pacchetto di riferimenti.
  Ora prova solo gli argomenti. Non si perde copertura: ogni caso resta un test a
  sé, `corpus_results` esegue l'archivio una volta con `--ss-results`, e il file
  dei risultati (intestazione, ordine, riscrittura, errori, opzioni incompatibili)
  lo prova `value_test.cpp` con una tabella piccola. I limiti di tempo non
  cambiano.

- **2026-12-12 — Proposte di metodo della 0.8.2 e della 0.4, e perdite di
  tempo.** Voce comune ai due repository. Nella pausa dopo la 0.8.2 di
  Tecnigrafo e la 0.4 di solid-space il responsabile decide, una per una, le
  proposte di [Tecnigrafo#1143](https://github.com/Matleyx78/tecnigrafo/issues/1143)
  e di [solid-space#443](https://github.com/Matleyx78/solid-space/issues/443) e
  le piste dell'analisi delle perdite di tempo
  ([Tecnigrafo#1197](https://github.com/Matleyx78/tecnigrafo/issues/1197):
  148 ore ferme nella 0.8.2, quasi sempre in attesa del responsabile). Come il
  2026-11-28, per repository una pull request di soli documenti e una di
  codice e CI:
  - **regole, nella pull request di documenti**
    ([agenti/catena.md](agenti/catena.md)):
    - **CI non finita** (#1143, punti 2 e 4): prima di `pronta` il revisore
      guarda una volta la CI dell'ultimo commit e la issue di `Closes #N`.
      CI non finita o rossa: [bloccante] «CI non finita» e correzioni; se è
      l'unica, l'esecutore aspetta la CI e mette lui `pronta`. Issue con
      `decisione`: niente `pronta`. Scartato il punto 3 (la sentinella che
      toglie `pronta`);
    - **Lavoro non completato** (#1143, Codex con il modello di serie): chi
      non corregge tutte le [bloccante] non passa alla revisione, commenta
      «Lavoro non completato» e termina senza `decisione`; non consuma un
      giro;
    - **macchina non assegnata** (#1143, macOS, punto 3): un job annullato
      con «not acquired» è la terza fermata senza `decisione`;
    - **una riga da copiare per scelta** in ogni [decisione], così si
      risponde anche dal telefono. Scartate le decisioni a orari fissi
      (#1197, pista 6): sulle decisioni vere non avrebbero anticipato nessuna
      risposta;
    - **Effetto pratico** (Tecnigrafo#1174, R9 e D12): una [decisione] su un
      numero o una geometria dice che cosa cambia in un disegno vero; sotto
      la tolleranza, nella fascia o fuori dall'uso reale non è una decisione,
      e lo smistamento la rimanda come applicazione della regola. La fascia
      non si allarga finché casi veri non lo chiedono;
    - **percorso critico** (#1197, pista 3): nel piano della gemella i PS che
      sbloccano il percorso critico di Tecnigrafo vanno in testa, con la
      fascia forte, e le issue che li aspettano dicono quando
      ([LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md));
    - **riferimenti** (#1143, 9 dicembre): chi scrive i riferimenti rilegge
      i valori attesi contro le regole scritte e lo dichiara (in Tecnigrafo
      c'era già, con `docs/verifica/domande.md` aggiunto alla lista);
  - **nella pull request di codice e CI**, con i documenti che descrivono
    script e workflow:
    - `scripts/passa.sh` rifiuta il passaggio in revisione se la CI
      dell'ultimo commit non è finita e verde (#1143, punto 1);
      `scripts/unisci.py` non unisce se la issue di `Closes` porta
      `decisione` (punto 4);
    - **Codex** (#1143, strada B): si prova sempre con la menzione; dopo un
      «Lavoro non completato» la catena mette `avvia-da-chat` con il
      messaggio pronto e il responsabile lo avvia dalla chat, con modello e
      impegno scelti. Scartati il dot, Codex in GitHub Actions con il piano
      Pro e lo scambio dei ruoli con Claude; la soluzione vera è la macchina
      locale;
    - **macOS** (#1143, punti 1 e 2): rilancio automatico, al massimo due
      volte per commit, dei job annullati con «not acquired»; `unisci.py`
      aspetta invece di rifiutare e, se la pull request è indietro rispetto a
      `main`, la aggiorna subito; la sentinella non mette `ferma` durante un
      rilancio. Scartato macOS fuori dalle pull request (punto 4);
    - **merge automatico** (#1197, pista 1b): ogni ora `unisci.py` unisce,
      senza etichetta, le pull request `pronta` con tutti i controlli verdi,
      con i controlli di oggi (revisione, `decisione` anche sulla issue,
      «main rosso», aggiornamento con `main`). Il responsabile legge dopo il
      merge; `AAA-UNISCI` resta per unire subito;
    - **pacchetti liberati** (solid-space#443, Catena 7; #1197, piste 4 e
      10): `scripts/liberati.py` anche in solid-space; nei due repository
      gira anche ogni ora e all'apertura della tappa, e non avvia una issue
      che aspetta un PS finché non ha la sua riga «Sottomodulo di
      solid-space», che il pacchetto usa per spostare il sottomodulo e che il
      workflow orario scrive prima di avviare;
    - **riferimenti** (#1143, 9 dicembre, solo Tecnigrafo): lettura a secco
      dei casi in attesa e controllo di forma del rapporto atteso in CI. In
      solid-space `valida_corpus.py` controlla già la forma dei casi in
      attesa;
    - **misura** (#1197): lo script della issue entra in
      `scripts/misura_pacchetti.py` di Tecnigrafo, senza doppi conteggi fra
      issue e pull request né `decisione` rimaste su issue chiuse, con la
      categoria «attesa della gemella» e tre misure distinte (ore con un
      pacchetto avviabile non partito, ore tolte al percorso critico,
      interventi del responsabile evitati). Il responsabile legge la quota
      settimanale ogni mercoledì mattina e la scrive nella issue «Uso
      settimanale degli abbonamenti»
      ([Tecnigrafo#1204](https://github.com/Matleyx78/tecnigrafo/issues/1204)),
      che la misura raccoglie a ogni chiusura;
  - **rimandato:** il lavoro di riserva avviato da solo (#1197, pista 2), fino
    alla macchina locale;
  - **macchina locale** ([Tecnigrafo#1174](https://github.com/Matleyx78/tecnigrafo/issues/1174),
    [solid-space#476](https://github.com/Matleyx78/solid-space/issues/476)):
    confermate D3–D8; D2 segue il merge automatico; D11 senza scambio dei
    ruoli (un tentativo con impegno più alto, poi arresto con il quesito), e
    quindi D13 cade; D12 come sopra. D10: prove F0–F3 subito in
    `prova-orchestratore` e, passata la F3, pilota su una catena dei
    repository veri anche a tappa aperta, come eccezione, con ADR e regole
    scritti prima. La macchina è la priorità. Nella
    [Tecnigrafo#1165](https://github.com/Matleyx78/tecnigrafo/issues/1165)
    le prove T3, T5, T6 e T8 non si fanno; resta la T10.

- **2026-12-12 — Gemella della 0.8.5 anticipata.** Voce comune ai due
  repository. La 0.8.3 e la 0.8.4 di Tecnigrafo (DWG) non chiedono niente a
  solid-space, e nella 0.8.2 l'attesa della gemella è stata la perdita più
  grossa sulla durata (circa 98 ore,
  [Tecnigrafo#1197](https://github.com/Matleyx78/tecnigrafo/issues/1197)).
  La gemella della 0.8.5 (richiesta
  [solid-space#329](https://github.com/Matleyx78/solid-space/issues/329),
  retini con lati di ellissi e spline) si apre durante la 0.8.3, avanza
  durante le due tappe del DWG con valutazione, ADR, contratto e pacchetti, e
  si chiude insieme alla 0.8.5. È una deroga ad «avanzano insieme» (ADR 0030
  di Tecnigrafo) e cambia la decisione del
  2026-12-01 nella [solid-space#324](https://github.com/Matleyx78/solid-space/issues/324),
  che rimandava ADR e contratto alla gemella. Il suo piano scrive fra i
  rischi le prestazioni indicative di PS17 della 0.4 e fissa gli obiettivi di
  tempo dei retini con lati curvi.

- **2026-12-12 — Prestazioni e prove della 0.4 al termine delle 0.8.x.** Voce
  comune ai due repository. Il banco delle prestazioni di PS17 il
  responsabile lo esegue in Release al termine di tutte le 0.8.x, insieme
  alle prove manuali di Tecnigrafo; lo stesso per le prove manuali su Linux e
  Windows della 0.4 di solid-space e per le sue parti dal lato di Tecnigrafo
  (promemoria [Tecnigrafo#1072](https://github.com/Matleyx78/tecnigrafo/issues/1072)).
  Se le prove mostrano un problema di prestazioni, si corregge con un lavoro
  fuori tappa, in solid-space, in Tecnigrafo o in tutti e due. La correzione
  di [solid-space#498](https://github.com/Matleyx78/solid-space/issues/498)
  (falso `-Wnull-dereference` con GCC 14 in Release), entrata dopo il tag
  `v0.4.0`, non porta una `v0.4.1`: Tecnigrafo compila solid-space senza gli
  avvisi come errori, e il sottomodulo si sposta con la gemella successiva.

- **2026-12-12 — Chiusura della 0.4 e pausa.** La tappa 0.4 è chiusa con il
  tag `v0.4.0`: cambiano la [ROADMAP](ROADMAP.md), con la riga della gemella
  della 0.8.5 (tappa 5, versione 0.5, in programma), le
  [note di rilascio](rilasci/0.4.md) e la
  [scheda](tappe/0.4-spline-e-curve-libere.md). Si chiude la
  [#443](https://github.com/Matleyx78/solid-space/issues/443); restano aperte
  la [#476](https://github.com/Matleyx78/solid-space/issues/476) (macchina
  locale, gemella della Tecnigrafo#1174) e la richiesta
  [#329](https://github.com/Matleyx78/solid-space/issues/329), per la gemella
  anticipata.

- **2026-12-30 — La macchina della catena anche in solid-space, spenta.** La
  macchina che avvia gli agenti lavora in Tecnigrafo dal 2026-12-26
  ([ADR 0063 di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/adr/0063-macchina-della-catena.md)),
  e servirà anche questo repository, con le linee da L1 a L6. Il responsabile
  decide:

  1. **Prima si prepara, poi si accende.** Script, workflow e regole arrivano
     adesso; finché `MOTORE_CATENA` manca o vale `github` la catena lavora come
     prima.
  2. **I posti sono tre in tutto**, uno per runner, per i due repository
     insieme, e li assegna **solo *Liberati* di Tecnigrafo**
     ([Tecnigrafo#1357](https://github.com/Matleyx78/tecnigrafo/pull/1357)).
     Con la macchina accesa *Dopo il merge* e *Liberati* di qui non fanno mai
     primi avvii, e lo scrivono nel log; le catene già aperte riprendono.
  3. **Il contratto non cambia regola:** una pull request con «Revisione del
     contratto: da fare» non si unisce senza il verbale, nemmeno con `pronta`.
  4. **La fascia**, con la macchina, il revisore la scrive come «[bloccante]
     Fascia: …», perché la macchina non conosce la classe [fascia]. Costa un
     giro in più.
  5. **La riga `**Impegno:**`** sta in ogni issue di pacchetto, riferimenti e
     revisione, oltre a «Modello e impegno».
  6. **La revisione del contratto `[X.Y-CS]`** finisce con `pronta` sulla issue,
     messa da chi la fa, se non ci sono buchi; con `decisione` se ce ne sono.
  7. **`scripts/controlla.sh`** prende i processi da `nproc`, che rispetta il
     limite che la macchina dà a ogni lavoro, anche per la compilazione.

  [ADR 0027](adr/0027-macchina-della-catena.md), accettato, che completa lo
  [0018](adr/0018-catena-degli-agenti.md); [AGENTS.md](../AGENTS.md), «Avviato
  dalla macchina»; [agenti/catena.md](agenti/catena.md), «Con la macchina della
  catena»; [LAVORO-IN-PARALLELO.md](LAVORO-IN-PARALLELO.md), «Le linee». Vengono
  dalla [#476](https://github.com/Matleyx78/solid-space/issues/476) e dalla
  [Tecnigrafo#1174](https://github.com/Matleyx78/tecnigrafo/issues/1174).

- **2026-12-30 — Contratto dei retini con lati curvi.** La revisione
  [#505](https://github.com/Matleyx78/solid-space/issues/505) aggiorna
  [ADR 0026](adr/0026-regioni-con-lati-di-ellissi-e-spline.md) e
  [any_region.hpp](../geom2d/include/solid_space/geom2d/any_region.hpp).
  Il responsabile decide:

  1. La fascia usa i soli dati coinvolti in ciascun giudizio geometrico.
     Le curve che concorrono allo stesso vertice si considerano insieme
     ([#506](https://github.com/Matleyx78/solid-space/issues/506)).
  2. Un tratto esattamente condiviso conta una volta nell'arrangiamento di
     `detectBoundary`. Nei contorni dati si conservano le percorrenze per
     la parità. Due contorni identici danno il conflitto `same` in
     `nestContours` e si annullano in `clipToRegion`. I tratti comuni si
     perturbano insieme
     ([#507](https://github.com/Matleyx78/solid-space/issues/507)).
  3. L'occhio chiuso da un autoincrocio è un pezzo, o due se attraversa
     l'inizio di una spline chiusa. Il pezzo che coincide con l'intera
     spline ne conserva i `double`
     ([#508](https://github.com/Matleyx78/solid-space/issues/508)).
  4. Fra le percorrenze di uno stesso tratto accreditato a una spline si
     sceglie quella che tiene insieme più tratti consecutivi nel verso del
     contorno e rispetta la cucitura. A parità vale il parametro iniziale
     minore in ordine esatto. Le percorrenze ridondanti si escludono dal
     contorno restituito
     ([#509](https://github.com/Matleyx78/solid-space/issues/509)).
  5. Se una giunzione rettilinea implicita non rappresenta una catena di
     collegamenti, i collegamenti si restituiscono come lati `Segment` con
     origine di link, in ordine di percorrenza. Un collegamento singolo è
     rappresentato dalla giunzione
     ([#510](https://github.com/Matleyx78/solid-space/issues/510)).

- **2026-12-30 — Piano della tappa 0.5.** Il responsabile approva tre scelte
  del [piano](tappe/0.5-retini-con-lati-curvi.md), sezione 5:

  1. **RS0**, un pacchetto di riferimenti solo per registrare
     `autocad-retini-curvi` in `sorgenti.json`: eccezione a «ogni RN al suo PN»,
     come nella 0.4. Senza, quattro blocchi di riferimenti sarebbero in catena
     sullo stesso file.
  2. **Banco e prove manuali al termine delle 0.8.x** di Tecnigrafo, insieme a
     quelli della 0.4 (2026-12-12): la 0.5 si chiude senza le misure, e uno
     sforamento si corregge con un lavoro fuori tappa.
  3. **Un secondo file di AutoCAD**, `autocad-retini-curvi-2`, per i
     comportamenti che l'[ADR
     0026](adr/0026-regioni-con-lati-di-ellissi-e-spline.md) dà per non provati:
     un lato curvo toccato da fuori e una spline che si incrocia, con in più una
     spline chiusa percorsa attraverso il suo inizio. Non blocca l'apertura della
     tappa, e una differenza dal contratto diventa una issue.

- **2027-01-01 — Una tappa aperta per linea, e il percorso del 3D.** Il
  responsabile ha deciso in Tecnigrafo, il 2026-12-31, come si arriva al 3D e come
  convivono le linee. Le decisioni stanno nel
  [DECISIONI.md di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/DECISIONI.md)
  e qui non si copiano: «tecnimech: percorso, decisioni e prove», «File in comune
  fra due linee» e «Quando si libera la linea di una tappa gemella». A solid-space
  toccano:

  1. **Le linee.** Una tappa aperta per linea, non più una per progetto; una tappa
     finita può restare in attesa accanto a quella nuova:
     [ADR 0028](adr/0028-linee.md), accettato, che sostituisce in parte
     l'[ADR 0007](adr/0007-tappe-su-richiesta.md), punto 12. Il responsabile lo
     adotta con la 0.5 aperta, perché senza non partono né la base 3D sulla L4 né il
     risolutore dei vincoli sulla L2.
  2. **Il primo traguardo** («tecnimech», punti 1 e 2). Una fetta sottile ma completa
     del 3D, con il risolutore dei vincoli in parallelo.
  3. **Nomi stabili** («tecnimech», punto 3). Il nome di una faccia dice la
     lavorazione, l'entità dello schizzo e il ruolo. I nomi sono di solid-space:
     dove OCCT non li dà, li ricava lui.
  4. **Albero delle lavorazioni** («tecnimech», punto 4). Sta qui, come lista
     ordinata di soli dati. Lo schizzo e i suoi vincoli restano in Tecnigrafo:
     l'albero dà il piano e chiede le curve.
  5. **Millimetri e tolleranze** («tecnimech», punto 7). Nel 3D il kernel lavora
     sempre in millimetri, con misure garantite da 0,01 mm a 10 m; un risultato con
     tolleranza oltre 0,001 mm si segnala. I risultati sono equivalenti fra i
     sistemi, non uguali bit per bit.

  I punti 3, 4 e 5 diventano ADR con le valutazioni della tappa che porta la base
  3D; fino ad allora nessun codice li attua. Cambiano anche la
  [ROADMAP](ROADMAP.md), la [VISIONE](VISIONE.md), [AGENTS.md](../AGENTS.md), il
  [modello di tappa](tappe/0000-modello.md), con la linea e i file in comune, e gli
  altri documenti che davano per scontata una sola tappa aperta.
