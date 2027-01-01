# Lavoro in parallelo

Come far lavorare più persone o più agenti IA sulla stessa tappa senza che si
intralcino. Il principio è uno: **GitHub è l'unico registro di chi fa cosa**, e
solo il responsabile assegna i pacchetti e unisce le pull request.

La modalità di controllo vale fin dalla tappa 0.1
([ADR 0004](adr/0004-robustezza-e-verifica.md)): chi scrive i riferimenti non è
chi scrive il codice, e un pacchetto che cambia il comportamento è finito quando i
test confermano i casi di verifica scritti prima. La guida pratica, passo per
passo, per il responsabile è in [GUIDA-RESPONSABILE.md](GUIDA-RESPONSABILE.md).

solid-space è un progetto autonomo: tutto ciò che serve per lavorarci sta in
questo repository. Con Tecnigrafo condivide il metodo, non i file (vedi
[GOVERNANCE.md](../GOVERNANCE.md), "Rapporto con Tecnigrafo").

## Le linee

Il lavoro dei due progetti si divide in **linee**, da `L1` a `L6`: sei in tutto,
per Tecnigrafo e solid-space insieme. Una linea è una fila di tappe che si
seguono. Le regole e lo stato sono in Tecnigrafo e qui non si copiano:
[LAVORO-IN-PARALLELO.md di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/LAVORO-IN-PARALLELO.md),
"Le linee", e la issue «Linee»
([Tecnigrafo#1347](https://github.com/Matleyx78/tecnigrafo/issues/1347)), una
sola per i due repository, che cambia solo il responsabile. Ogni issue di una
tappa porta l'etichetta della sua linea.

Con la macchina della catena i posti sono in comune e le linee guidano gli avvii
dei due repository: sceglie *Liberati* di Tecnigrafo, che avvia anche le issue
di qui, e qui nessuna issue parte da sola per la prima volta
([ADR 0027](adr/0027-macchina-della-catena.md)). Senza la macchina sono un
promemoria.

## Come leggere i riferimenti

GitHub usa **una sola numerazione** per issue e pull request: ogni elemento nuovo,
qualunque sia il tipo, prende il numero successivo. Per questo un numero può
indicare una issue o una pull request.

| Scrittura | Significato | Dove si trova |
|---|---|---|
| `[0.2-P3]` | tappa 0.2, pacchetto P3 | titolo della issue del pacchetto |
| `[0.2-R3]` | tappa 0.2, riferimenti del pacchetto P3 | titolo della issue dei riferimenti |
| `[0.3-C]` | tappa 0.3, revisione del contratto ([CONTRATTI.md](CONTRATTI.md)) | titolo della issue della revisione |
| `#5` | issue o pull request numero 5 | scheda **Issues** o **Pull requests** |
| `Closes #5` | la pull request, quando viene unita, chiude la issue 5 | descrizione della pull request |
| `p0.2-03-…` | ramo su cui si lavora al pacchetto P3 della tappa 0.2 | scheda **Branches** |
| `r0.2-03-…` | ramo dei riferimenti del pacchetto P3 della tappa 0.2 | scheda **Branches** |
| `c0.3-…` | ramo della revisione del contratto della tappa 0.3 | scheda **Branches** |

Il documento della tappa (`docs/tappe/…`) riporta per ogni pacchetto il numero
della sua issue; ogni pull request riporta in alto la issue che chiude.

**Prefissi dei due progetti, dalla tappa di Tecnigrafo 0.8.** Perché nelle chat
non ci siano due «P20» (uno di Tecnigrafo e uno di solid-space), i pacchetti di
solid-space si scrivono `PS`, `RS`, `CS` (`[0.3-PS5]`, `[0.3-RS5]`, `[0.3-CS]`)
e quelli di Tecnigrafo `PT`, `RT`, `CT`; i rami seguono (`ps0.3-05-…`). Le
tappe già chiuse restano con `P`, `R`, `C`, e nulla si rinomina. Valgono dopo il
pacchetto della tappa 0.7.5 di Tecnigrafo che adegua script e controlli della
CI, anche `tests/corpus/valida_corpus.py` ([DECISIONI.md](DECISIONI.md),
2026-11-07).

## Chi fa cosa

| Chi | Etichetta | Lavoro |
|---|---|---|
| Responsabile | — | piano della tappa, ADR, revisione dei riferimenti, merge, prova manuale, rilascio |
| Claude | `agente:claude` | pacchetti impegnativi e la maggior parte dei medi, anche in più sessioni nello stesso momento; riferimenti e revisione delle pull request dei pacchetti di Codex; piano della tappa insieme al responsabile |
| Codex | `agente:codex` | revisione del contratto di ogni tappa e delle correzioni scritte da altri ([CONTRATTI.md](CONTRATTI.md)); riferimenti e revisione delle pull request dei pacchetti di Claude; pacchetti facili e medi che il piano non dà a Claude; pull request di chiusura della tappa |

Gli agenti sono due ([DECISIONI.md](DECISIONI.md), 2026-11-11). Ogni pacchetto
fa un **giro a tre**: un agente scrive i riferimenti, l'altro realizza il
pacchetto, e chi ha scritto i riferimenti rivede la pull request del lavoro.
Quindi Codex, Claude, Codex per i pacchetti di Claude, e Claude, Codex, Claude
per quelli di Codex. Ogni lavoro si avvia con un commento nella sua issue, e gli
agenti si passano revisione e correzioni da soli (sezione 4). Le etichette `agente:gemini`, `agente:gemini-argon` e `agente:copilot`
restano su GitHub, ma non si assegnano.

Questi ruoli valgono dalla tappa che corrisponde alla 0.8 di Tecnigrafo; il
piano della tappa 0.2 resta com'è. Più sessioni di Claude nello stesso momento
usano la stessa etichetta: `AA-Presa in carico` basta perché due sessioni non
prendano la stessa issue. `agente:claude-2` non si usa più e non è su nessuna
issue aperta.

Chi lavora a un pacchetto non scrive i suoi riferimenti, e viceversa. Vale
anche per i **modelli**: chi scrive i riferimenti usa un modello diverso da chi
realizza il pacchetto, e chi rivede una pull request un modello diverso da chi
l'ha scritta; pull request e verbali dicono il modello usato. Le
etichette servono perché gli agenti lavorano tutti attraverso l'account GitHub
del responsabile, e non si possono distinguere in altro modo. La lista delle
issue filtrata per etichetta mostra in ogni momento chi sta facendo cosa.

### Dove può scrivere un agente

Un agente che lavora a solid-space scrive codice e documenti **solo in
solid-space**. In Tecnigrafo e negli altri repository può leggere e, se il
responsabile glielo chiede indicando la issue o la pull request, scrivere un
commento: nient'altro. La regola completa è in [AGENTS.md](../AGENTS.md), "Dove
puoi scrivere"; come farla rispettare, nella guida del responsabile, in
Tecnigrafo:
[GUIDA-RESPONSABILE.md](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/GUIDA-RESPONSABILE.md), sezione A1.

## 1. Preparare il piano

Il piano dettagliato della tappa (modello in [tappe/0000-modello.md](tappe/0000-modello.md))
dice, per ogni pacchetto:

- **Difficoltà**, **agente**, **modello** e **impegno** del lavoro (vedi sotto);
- **Riferimenti**: l'agente che li scrive, oppure "non servono" con il motivo
  (documentazione, note di rilascio, infrastruttura che non cambia il
  comportamento);
- **Contratto**: le intestazioni pubbliche del contratto che il pacchetto
  realizza o usa. Servono agli agenti per riconoscere le issue `contratto` che
  lo bloccano ([AGENTS.md](../AGENTS.md), condizione 5);
- **Dipende da**: le issue che devono essere chiuse prima. Due pacchetti che toccano
  gli stessi file sono **sempre** legati da "Dipende da", così non possono partire
  insieme. Nessuna eccezione: nemmeno l'elenco dei casi in attesa è un file
  condiviso, perché è la cartella `tests/corpus/in-attesa/` con un file per blocco
  di riferimenti, che il pacchetto di riferimenti aggiunge e quello di lavoro
  cancella (ADR 0005, punto 4). Una dipendenza da una pull request si scrive come la
  issue che quella pull request chiude: GitHub non accetta una issue «bloccata da»
  una pull request. La regola dei file comuni vale anche fra due tappe aperte
  insieme: il piano della seconda elenca i file in comune e lega i pacchetti che li
  modificano. Lì c'è una sola eccezione: nei documenti dove si aggiungono solo righe
  basta aggiornare il ramo ([ADR 0028](adr/0028-linee.md), punto 1).

**A nessun pacchetto deve mancare qualcosa il giorno in cui parte**
([DECISIONI.md](DECISIONI.md), 2026-11-21, dalle decisioni della pausa dopo la
0.8 di Tecnigrafo):

- **Prova a secco dei riferimenti.** Ogni scheda con riferimenti ha
  un'appendice con un caso d'esempio vero del corpus, senza valori attesi
  ([tappe/0000-pacchetto.md](tappe/0000-pacchetto.md)). Se non si scrive con
  il formato e il validatore di `main`, manca uno strumento: diventa un
  pacchetto dell'**onda 0**, da cui dipendono gli RS che lo usano. Se si scrive
  solo con una funzione di un pacchetto che non è fra le dipendenze, manca una
  dipendenza: si aggiunge. Se il pacchetto cambia una risposta del corpus
  (valori, esiti, diagnosi), la prova a secco elenca i casi o i riferimenti di
  Tecnigrafo che ne dipendono e dice quando e come Tecnigrafo li aggiorna con
  il sottomodulo: il legame si vede solo dopo l'aggiornamento del sottomodulo.
- **Percorso critico di Tecnigrafo in testa.** Vanno in testa, con la fascia
  forte, i PS che sbloccano riferimenti o pacchetti di Tecnigrafo sul suo
  percorso critico, e il piano dice quando li aspetta (onda o data
  indicativa). Nella 0.4 l'attesa di PS11 e PS12 ha tenuto fermo il percorso
  critico di Tecnigrafo circa 98 ore
  ([Tecnigrafo#1197](https://github.com/Matleyx78/tecnigrafo/issues/1197);
  [DECISIONI.md](DECISIONI.md), 2026-12-12).
- **Pacchetti trasversali in testa.** Un pacchetto che cambia ciò che tutti i
  casi o tutti i rapporti contengono va **in testa** all'ordine; in coda solo
  con un motivo scritto nel piano e l'elenco dei casi da aggiornare; mai in
  mezzo.
- **Onde larghe.** L'obiettivo è fino a **8 catene in parallelo**: le onde si
  costruiscono con fino a 8 pacchetti indipendenti, senza obbligo.
- **Regole numeriche.** Qui non c'è un documento a parte: le regole sono il
  contratto, nell'[ADR 0013](adr/0013-esatto-dove-serve.md) e nelle
  intestazioni. Una scheda che confronta o sceglie fra valori quasi uguali cita
  la regola dell'ADR o dell'intestazione che la decide; se manca, è un buco del
  contratto ([agenti/contratto.md](agenti/contratto.md)). Tecnigrafo raccoglie
  le sue in `docs/REGOLE-NUMERICHE.md`, che cita il contratto senza ricopiarlo.
- **Revisione del piano.** Prima dell'apertura l'altro agente rilegge il piano
  intero, in un solo giro, come dice la guida del responsabile, B4a, con
  questo repository al posto di Tecnigrafo (i punti in
  [agenti/revisione.md](agenti/revisione.md), "Revisione del piano"). Le prove
  a secco restano essenziali: se una richiede più di qualche riga, il pacchetto
  va diviso. Preparare una tappa non deve costare più che farla.

### La revisione del contratto

Una tappa che realizza intestazioni del contratto comincia con il pacchetto
`[X.Y-C]`, **revisione del contratto**: un agente di fascia forte, diverso da chi
ha scritto gli ADR (di norma Codex), controlla ogni funzione con la lista di
[CONTRATTI.md](CONTRATTI.md) e apre una issue `contratto` per ogni buco; il
responsabile decide, e una sola pull request applica le decisioni. Tutte le
issue di riferimenti e di lavoro che realizzano o usano quelle intestazioni lo
citano in «Dipende da». Costa una sessione forte all'inizio della tappa, contro
i pacchetti fermati a metà e le decisioni rincorse tra le chat della tappa 0.2.

Anche ogni pull request che **corregge** il contratto dopo l'accettazione (che
applica la decisione di un buco, o quella dello stesso `[X.Y-C]`) si rivede con
la lista prima del merge, da un agente diverso da chi l'ha scritta, sul testo
dopo la correzione: lo dice la riga **Revisione del contratto: da fare** nella
sua descrizione ([CONTRATTI.md](CONTRATTI.md), «Le correzioni del contratto»).

### Pacchetti leggeri

Ogni sessione di un agente paga un costo fisso in token prima di scrivere una
riga: legge le regole, il pacchetto, gli ADR e il codice che tocca. Poi ogni
pacchetto costa una CI e un merge. Il piano tiene basso il primo costo e non
moltiplica il secondo:

- **Una scheda per pacchetto.** Ogni pacchetto ha la sua scheda,
  `docs/tappe/X.Y/PN-<nome>.md` (modello in
  [tappe/0000-pacchetto.md](tappe/0000-pacchetto.md)), autosufficiente:
  l'agente legge quella, non il piano intero. Le regole della tappa che lo
  riguardano si ripetono nella scheda, in breve.
- **Un componente per pacchetto**, più i suoi test e le righe dei file comuni.
- **Misura.** Al massimo una quindicina di file e circa 600 righe di codice
  cambiate; test, documenti e casi di riferimento non contano, né per i file né
  per le righe. Un pacchetto più grande si divide, di solito lungo i confini
  naturali (un predicato, un'operazione, una famiglia di casi, un'intestazione).
- **Non troppo piccoli.** Un pacchetto con meno di circa 150 righe di codice si
  unisce a un vicino dello stesso componente, salvo che sia un'unità che si
  verifica da sola (un predicato, un'operazione, una famiglia di casi) o
  infrastruttura: ogni pacchetto costa comunque una sessione, una CI, una
  revisione e un merge, e spesso una pull request di riferimenti.
- **Dividere.** Si preferiscono pacchetti medi, ma un pacchetto si divide solo
  per un motivo che il piano scrive in una riga: supera la misura; oppure la
  divisione toglie una parte da una catena di file comuni o fa partire prima
  un pacchetto che Tecnigrafo aspetta, o separa le decisioni da prendere dal
  codice da scrivere (con «Modello e impegno», qui sotto, il codice va in
  fascia media). Due parti che toccano gli stessi file restano in catena, e
  dividerle allunga la tappa di un pacchetto. Le schede nate dallo stesso
  pacchetto si citano a vicenda in «Da leggere», passano insieme dalla
  revisione del contratto, e l'ultima ha i casi che vedono l'insieme. Un
  pacchetto iniziale di sola interfaccia si fa solo se toglie file comuni a più
  pacchetti o ne fa partire due in parallelo.
- **Riferimenti della stessa misura.** Un pacchetto di riferimenti copre un
  solo pacchetto di lavoro, anche quando questo è una parte di un pacchetto
  diviso: ogni `RN` al suo `PN`. Dove un pacchetto chiede casi delicati e casi
  ordinari, i suoi riferimenti si dividono in blocchi con la lettera: per
  esempio `RS14a`, di fascia forte, con i casi delicati, e `RS14b`, leggero,
  con gli ordinari. Oltre una ventina di casi si divide per area.

### Modello e impegno

Il piano suggerisce, per ogni pacchetto, la **fascia di modello** e
l'**impegno** (quanto ragionamento chiedere, dove lo strumento lo permette).
Sono indicazioni: il responsabile sceglie il modello quando avvia l'agente. I
nomi dei modelli cambiano, la fascia resta.

La tabella elenca i modelli disponibili al responsabile a novembre 2026, con il
livello di ragionamento da scegliere. I modelli della stessa riga hanno capacità
simile secondo una misura indipendente dai produttori, l'Intelligence Index di
[Artificial Analysis](https://artificialanalysis.ai/models) (tra parentesi;
più alto è meglio). Quando cambiano i modelli si aggiorna la tabella con la
stessa fonte. La stessa tabella è in Tecnigrafo: chi la aggiorna in un progetto
la allinea anche nell'altro.

| Fascia | Per | Claude | Codex |
|---|---|---|---|
| **forte** | decisioni delicate: interfacce pubbliche nuove, comportamenti con casi limite che nessun documento fissa, riferimenti con calcoli delicati, revisione del contratto | Opus 5.5 medio (51) o alto (54) | astra medium (50) |
| **medio** | pacchetti medi: uno schema già presente nel codice, infrastruttura di build e CI, codice che traduce decisioni già scritte | Opus 5.5 medio (51) | sol medium (48) o astra light (46) |
| **leggero** | pacchetti facili: documentazione, note di rilascio, piccoli ritocchi; riferimenti ordinari e revisioni | Opus 5.5 basso | luna alto (32) o sol light (42) |

I riferimenti con calcoli delicati (predicati, tolleranze, casi limite
geometrici; in particolare curve parallele, raccordi e intersezioni) li scrive
un agente di fascia forte, diverso da chi farà il pacchetto di lavoro: Codex
per i pacchetti di Claude, e Claude per quelli di Codex. I riferimenti ordinari
(i casi senza calcoli delicati) possono andare in fascia leggera, sempre
all'altro agente.

Claude lavora solo con Opus, in tutte le fasce: la fascia e il piano ne
scelgono solo l'impegno ([DECISIONI.md](DECISIONI.md), 2026-12-05). La quota
del piano Max lo permette, e un modello più forte fa meno giri di correzione.
`scripts/avvia.sh` e `.github/workflows/claude.yml` avviano sempre Opus.

| Impegno | Quando |
|---|---|
| **alto** | il pacchetto richiede di ragionare su casi limite (tolleranze, punti quasi allineati, facce tangenti) o di progettare interfacce |
| **medio** | il lavoro segue uno schema già presente nel codice |
| **basso** | il lavoro è meccanico: testi, elenchi, documenti |

**La riga dell'impegno.** Ogni issue di pacchetto, di riferimenti e di revisione
del contratto porta anche una riga a sé con il solo impegno, uno fra questi:

```text
**Impegno:** basso|medio|alto|molto alto|massimo
```

È quella che legge la macchina della catena; senza, sceglie l'impegno dalla
difficoltà. «Molto alto» e «massimo» sono per i casi in cui il piano li chiede.
La riga «Modello e impegno» resta, per chi avvia l'agente dalla chat, e dice lo
stesso impegno. `scripts/avvia.sh` legge prima «Impegno» e, se manca, «Modello e
impegno».

Di norma: facile → leggero e basso; media → medio e medio; impegnativa →
forte e alto. La fascia forte va a chi prende decisioni delicate: progettare
un'interfaccia nuova, scegliere un comportamento con casi limite che nessun
documento fissa, scrivere i riferimenti con calcoli delicati, rivedere il
contratto. Un pacchetto che traduce in codice decisioni già scritte (nella
scheda, nel contratto o in un ADR) e coperte da riferimenti di fascia forte è
medio anche se il codice è delicato; la sua pull request ha una revisione
mirata, in fascia forte, dall'altro agente. Il piano scrive in una riga perché
un pacchetto resta impegnativo ([DECISIONI.md](DECISIONI.md), 2026-11-11).

**Pacchetti che estendono il corpus o il suo validatore.** Un pacchetto che
estende il formato del corpus o il validatore a **più di due** tipi nuovi ha la
difficoltà della somma delle schede che descrive: **si divide**, un pacchetto
per gruppo di tipi. Resta la regola dei pacchetti non troppo piccoli, qui
sopra ([DECISIONI.md](DECISIONI.md), 2026-11-21).

## 2. Aprire la tappa: issue ed etichette

All'apertura si creano, nel milestone `vX.Y`:

- una issue `[X.Y-PN]` per ogni pacchetto, con le etichette `tappa-X.Y`,
  `pacchetto`, la difficoltà, la linea (`L1`–`L6`) e `agente:…` secondo il
  piano;
- una issue `[X.Y-RN]` per ogni pacchetto che ha riferimenti, con le etichette
  `tappa-X.Y`, `riferimenti`, la difficoltà, la linea e `agente:…` di chi li
  scrive. La issue del lavoro la cita nella riga "Dipende da";
- se la tappa realizza intestazioni del contratto, la issue `[X.Y-C]` della
  revisione, con le etichette `tappa-X.Y`, `pacchetto`, `contratto`,
  `impegnativa`, la linea e `agente:…` di chi la fa, se non esiste già (di
  norma si crea prima, appena gli ADR sono accettati: [CONTRATTI.md](CONTRATTI.md),
  «Quando»). Le issue di riferimenti e di lavoro che realizzano o usano quelle
  intestazioni la citano in «Dipende da».

La difficoltà (`facile`, `media` o `impegnativa`) è quella della colonna
*Difficoltà* del piano: chi apre la tappa la copia, non la decide. Serve a
scegliere l'agente quando ce n'è più d'uno disponibile. Tecnigrafo usa le
stesse etichette.

Il testo di ogni issue cita la scheda del pacchetto (`docs/tappe/X.Y/PN-<nome>.md`)
e ne riporta modello e impegno, così l'agente parte da lì.

Le etichette del progetto sono `idea`, `pacchetto`, `riferimenti`, `contratto`,
`richiesta`, `proposta`, `tappa-X.Y`, `facile`, `media`, `impegnativa`,
`agente:claude`, `agente:codex`, le linee da `L1` a `L6` e `AA-Presa in carico`
(sezione 5);
`agente:gemini`, `agente:gemini-argon` e `agente:copilot` restano, ma non si
assegnano.
`agente:claude-2` non è più su nessuna issue aperta e si può eliminare.

Le issue le può creare Claude, partendo dal piano, quando il responsabile glielo
chiede.

### Le dipendenze

Le dipendenze di una issue si segnano in due modi, che dicono la stessa cosa:

- la riga «Dipende da» del testo, che fa fede per gli agenti
  ([AGENTS.md](../AGENTS.md), "Se ti chiedono di prendere il prossimo
  pacchetto");
- la relazione nativa «bloccata da» di GitHub, che le mostra nelle liste e nel
  Project.

Servono i numeri delle issue, quindi chi apre la tappa procede in quest'ordine:

1. crea tutte le issue, nell'ordine del piano (in cui ogni dipendenza viene
   prima di chi la richiede);
2. riscrive il testo di ognuna con i numeri nella riga «Dipende da»;
3. per ogni dipendenza segna «bloccata da», **solo tra issue di solid-space**:

   ```sh
   gh api repos/Matleyx78/solid-space/issues/<m>/dependencies/blocked_by \
     -F issue_id=<id>
   gh api repos/Matleyx78/solid-space/issues/<n> --jq .id   # l'<id> di una issue
   ```

   `<m>` è la issue che aspetta e `<id>` l'id numerico della issue che la
   blocca, che non coincide con il suo numero `<n>`.

Se GitHub rifiuta una dipendenza non si ferma nulla: resta la riga «Dipende
da» e chi apre la tappa lo scrive al responsabile. Quando si aggiungono
pacchetti a tappa aperta, le dipendenze si segnano solo per le issue nuove.

## 3. Riferimenti

1. L'agente dei riferimenti prende una issue `[X.Y-RN]` alla volta, scrive i casi
   di verifica e apre una pull request (regole in [AGENTS.md](../AGENTS.md),
   sezione "Robustezza e verifica").
2. Il responsabile la rivede: è il punto in cui la sua attenzione rende di più.
   Controlla che ogni condizione "Fatto quando" del pacchetto abbia un caso, che
   i valori attesi siano giusti, e che i file presi dal web abbiano una licenza
   adatta (la CI controlla l'hash, non la licenza).
3. Unita la pull request, il pacchetto di lavoro collegato può partire.

I pacchetti di riferimenti non dipendono l'uno dal merge dell'altro, quindi si
avviano tutti insieme, ciascuno con il suo commento (sezione 4). La pull request
porta la riga `Avvia dopo il merge: #<pacchetto>` e, con la CI verde,
l'etichetta `pronta`; il responsabile li rivede poi uno alla volta, come sopra,
e al merge il pacchetto di lavoro parte da solo
([docs/agenti/catena.md](agenti/catena.md)).

## 4. Avviare l'agente

Di norma un lavoro si avvia con **un solo commento** nella sua issue, e gli
agenti si passano il lavoro da soli: revisione, correzioni, giri successivi,
ripresa dopo una decisione, partenza dopo un merge
([docs/agenti/catena.md](agenti/catena.md);
[ADR 0018](adr/0018-catena-degli-agenti.md)). Il commento, le etichette
`pronta`, `decisione` e `ferma` e la preparazione del repository sono nella
guida del responsabile, in Tecnigrafo:
[GUIDA-RESPONSABILE.md](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/GUIDA-RESPONSABILE.md),
A2a. `scripts/avvia.sh <issue>` scrive lo stesso commento dal terminale, con
l'impegno della riga «Impegno» della issue (o, se manca, della riga «Modello e
impegno»), e solo se la issue non aspetta altro; con `DRY_RUN=1` davanti mostra il testo senza
scriverlo.

Da una chat, per esempio per scegliere il modello di Codex, il messaggio
normale è sempre lo stesso: l'agente sceglie da solo il pacchetto
giusto con le regole di [AGENTS.md](../AGENTS.md) ("Se ti chiedono di prendere il
prossimo pacchetto").

```text
Lavora sul repository Matleyx78/solid-space. Leggi AGENTS.md e seguilo alla
lettera. Prendi il prossimo pacchetto della tappa 0.2 assegnato a te, secondo le
regole di AGENTS.md. Realizzalo, apri la pull request, porta la CI al
verde e fermati, come dice AGENTS.md.
```

Avviato dalla chat, l'agente passa il lavoro alla catena se il messaggio
aggiunge «alla fine fai il passaggio come dice docs/agenti/catena.md».

Se serve far partire un pacchetto preciso, si indicano issue e ramo:

```text
Lavora sul repository Matleyx78/solid-space. Leggi AGENTS.md e seguilo alla
lettera. Realizza solo il pacchetto P3 della tappa 0.2 (issue #12), che è
assegnato a te. Lavora sul ramo p0.2-03-orient2d, partendo da main
aggiornato. Alla fine apri una pull request che chiuda la issue #12, porta la CI
al verde e fermati, come dice AGENTS.md.
```

Mai dare compiti generici ("continua il progetto", "sistema quello che serve"):
un agente senza pacchetto preciso sconfina.

## 5. Mentre lavorano

- Ogni agente lavora **solo sul suo ramo** e apre **una sola pull request**.
- Nessuno scrive su `main` o sui rami degli altri.
- Se un agente scopre che gli serve un file non previsto, si ferma e lo scrive
  nella issue: decide il responsabile.
- Se un agente trova un buco nel contratto, si ferma prima di scrivere codice o
  casi e apre una issue `contratto` ([CONTRATTI.md](CONTRATTI.md), «I buchi
  trovati più tardi»). Finché è aperta, nessun pacchetto che realizza o usa
  quell'intestazione parte; quando la decisione cambia l'intestazione, chi la
  applica avvisa con un commento i pacchetti già in lavorazione su di essa.
- Se un agente ritiene sbagliato un riferimento, si ferma e lo scrive nella
  issue. La correzione è una nuova pull request di riferimenti, mai una modifica
  nella pull request di lavoro.
- Chi prende in carico una issue (per realizzarla) o una pull request già aperta
  (per rivederla, correggerla o risolvere un conflitto) le mette **per prima
  cosa** l'etichetta `AA-Presa in carico` con un commento che dice chi è, e la
  toglie quando ha finito. Una issue o una pull request con quell'etichetta non
  si tocca: ci sta già lavorando qualcun altro. I comandi sono in
  [AGENTS.md](../AGENTS.md).
- Nessun agente scrive in Tecnigrafo, salvo un commento richiesto dal
  responsabile ([AGENTS.md](../AGENTS.md), "Dove puoi scrivere").

## 6. Unire

- Il responsabile unisce **una pull request alla volta**, con *Squash and merge*,
  solo con la CI verde. Prima guarda la scheda **Files changed**: i file devono
  essere quelli del pacchetto, e una pull request di lavoro non deve toccare i
  casi di `tests/corpus/` che non sono suoi (la CI lo controlla, dalla consegna
  del pacchetto P3 della tappa 0.1).
- Dopo ogni merge, le altre pull request aperte mostrano il pulsante **Update
  branch**: si preme, la pull request si allinea a `main` e la CI riparte.
- Se due pacchetti toccano lo stesso file comune (per esempio
  `tests/CMakeLists.txt`), vale una regola fissa: **chi arriva dopo si aggiorna**.
  Si chiede all'agente di quella pull request di risolvere il conflitto.
- Una pull request scritta da un modello viene rivista da un modello diverso
  prima del merge, mai dallo stesso: la rivede l'agente che ha scritto i
  riferimenti del pacchetto, quindi Codex le pull request di Claude e Claude
  quelle di Codex (guida del responsabile, in Tecnigrafo:
  [GUIDA-RESPONSABILE.md](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/GUIDA-RESPONSABILE.md),
  B9). La decisione resta del responsabile.

## 7. Chiudere un pacchetto

Con il merge la issue si chiude da sola (`Closes #…`). Il responsabile toglie
l'etichetta `agente:…` solo se il pacchetto viene abbandonato senza pull request:
dopo 14 giorni senza notizie il pacchetto torna libero
([CONTRIBUTING.md](../CONTRIBUTING.md)).

## 8. Chiudere la tappa

Quando tutte le issue del milestone sono chiuse, un agente (di norma Codex) apre
la **pull request di chiusura**, sul ramo `docs/chiusura-X.Y`, che:

- spunta nel documento della tappa ogni criterio di chiusura, indicando per
  ciascuno i casi di verifica o i test che lo provano, oppure "da provare a mano";
- scrive le note di rilascio `docs/rilasci/X.Y.md` (la cartella nasce con la
  prima chiusura), con la tabella della prova manuale da compilare;
- aggiorna lo stato in [ROADMAP.md](ROADMAP.md) e nel [README](../README.md).

Il responsabile esegue la prova manuale (sezione 7 del documento della tappa),
compila la tabella, unisce la pull request e pubblica la versione (regole in
[ROADMAP.md](ROADMAP.md), "Chiudere una tappa").

La pull request di chiusura non decide le regole di metodo né le idee: lo si fa
dopo, nella **pausa tra le tappe**. Con la linea ferma, il responsabile decide le
idee aperte, le proposte della issue «[X.Y] Proposte di metodo» e le correzioni
dei documenti, che si applicano in una pull request di soli documenti; solo
dopo si apre la tappa successiva della linea, salvo le eccezioni
dell'[ADR 0028](adr/0028-linee.md), punto 3. Le altre linee non si fermano (guida
del responsabile, in Tecnigrafo:
[GUIDA-RESPONSABILE.md](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/GUIDA-RESPONSABILE.md),
B13).
