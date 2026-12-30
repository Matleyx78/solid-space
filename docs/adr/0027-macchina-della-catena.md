# ADR 0027: La macchina della catena anche in solid-space

- **Stato:** Accettato
- **Data:** 2026-12-30
- **Completa:** [ADR 0018](0018-catena-degli-agenti.md) (catena degli agenti
  avviata con un commento), che resta valido e non cambia

## Contesto

Dal 26 dicembre 2026 in Tecnigrafo gli agenti li avvia una macchina del
responsabile, con modello e impegno scelti, e i passaggi li fa lei
([ADR 0063 di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/adr/0063-macchina-della-catena.md)).
Qui la catena lavora ancora solo con le menzioni, che da metà dicembre per Codex
non avviano più niente. La
[#476](https://github.com/Matleyx78/solid-space/issues/476) chiede la stessa
macchina nella stessa forma, con ciò che qui è diverso: la revisione del
contratto, le richieste e le dipendenze fra i due repository. Che una macchina
sola serva due repository è provato in `prova-orchestratore` dal 25 dicembre
([Tecnigrafo#1165](https://github.com/Matleyx78/tecnigrafo/issues/1165)).

## Decisione

1. **La stessa macchina, le stesse regole.** I punti 1–13 dell'ADR 0063 di
   Tecnigrafo valgono anche qui, con le differenze di questo ADR. Le regole per
   gli agenti sono in [AGENTS.md](../../AGENTS.md), «Avviato dalla macchina», e
   in [catena.md](../agenti/catena.md), «Con la macchina della catena»; quelle
   per il responsabile nella guida comune, A2b e A2c.
2. **Un interruttore per repository.** La variabile `MOTORE_CATENA` di
   solid-space è separata da quella di Tecnigrafo. Se manca o vale `github`, la
   catena è quella dell'ADR 0018. Con `locale` lavora la macchina. La cambia
   solo il responsabile, a mano.
3. **Script propri, stessa forma.** Gli script vengono da Tecnigrafo e restano
   copie adattate: una modifica fatta là non cambia da sola la catena di qui.
4. **Merge alla `pronta`, conflitti all'esecutore, revisione senza aspettare la
   CI**, come in Tecnigrafo dal 29 dicembre, ma **solo con la macchina accesa**.
   Senza, il merge automatico resta quello di ogni ora.
5. **Il contratto.** Una pull request con «Revisione del contratto: da fare», o
   intitolata `[X.Y-CS]`, non si unisce mai senza il «Verbale della revisione
   del contratto», né con `pronta` né con `AAA-UNISCI`. Un buco nuovo resta una
   [decisione] del responsabile.
6. **I posti sono in comune, e li assegna solo Tecnigrafo.** I runner sono tre
   per i due repository. *Liberati* di Tecnigrafo conta le catene aperte di tutti
   e due e avvia le issue libere di tutti e due, nell'ordine della issue «Linee»
   ([Tecnigrafo#1357](https://github.com/Matleyx78/tecnigrafo/pull/1357)). Qui,
   con la macchina accesa, *Dopo il merge* e *Liberati* non fanno mai primi
   avvii: scrivono nel log le issue libere. Le catene già aperte riprendono da
   qui, e il responsabile può sempre avviare una issue a mano.
7. **Dipendenze fra i repository.** A ogni merge di qui *Dopo il merge* avvia
   *Liberati* di Tecnigrafo, che avvia le issue liberate nei due repository e
   scrive in quelle di Tecnigrafo la riga del sottomodulo (decisioni del 21
   dicembre 2026,
   [Tecnigrafo#1174](https://github.com/Matleyx78/tecnigrafo/issues/1174)). Usa
   il segreto `LIBERATI_TOKEN`, che può solo avviare i workflow di Tecnigrafo;
   se manca, lo dice un avviso e le issue aspettano il giro successivo.
8. **Le richieste** restano fuori dalla macchina: le apre e le valuta il
   responsabile (ADR 0007).
9. **La fascia.** La macchina conosce solo [bloccante], [decisione] e
   [facoltativa]: con sole [fascia] metterebbe `pronta` senza farle correggere.
   Con la macchina il revisore scrive una fascia come «[bloccante] Fascia: …», e
   la correzione passa dal giro successivo. Senza la macchina resta la classe
   [fascia], senza un altro giro.
10. **La riga dell'impegno.** Ogni issue di pacchetto, di riferimenti e di
    revisione porta la riga `**Impegno:** basso|medio|alto|molto alto|massimo`,
    che la macchina legge, oltre a «Modello e impegno». `scripts/avvia.sh` legge
    la prima e, se manca, la seconda.
11. **La fine della revisione del contratto.** La revisione `[X.Y-CS]` non ha
    una pull request, e la macchina la considera finita dall'etichetta della
    issue. Senza buchi chi la fa mette `pronta`; con almeno un buco mette
    `decisione`, e riparte quando il responsabile ha deciso.
12. **I processi della pre-verifica.** `scripts/controlla.sh` prende il loro
    numero da `nproc`, che rispetta `OMP_NUM_THREADS`, e lo passa anche a
    `cmake --build`: ogni lavoro resta entro i processori e la memoria che la
    macchina gli dà.

## Alternative considerate

- **Dividere i tre posti fra i due repository** con due valori di
  `LIMITE_CATENE`: un posto vuoto da una parte non servirebbe all'altra, e
  l'ordine delle linee non varrebbe fra i due.
- **Un *Liberati* per repository, che conta anche le catene dell'altro**: due
  giri insieme prenderebbero lo stesso posto, e la precedenza fra le linee si
  calcolerebbe due volte.
- **Insegnare [fascia] alla macchina**: eviterebbe il giro in più, ma sarebbe una
  classe solo per questo repository.
- **Far leggere alla macchina «Modello e impegno»**: due forme della stessa riga
  da tenere allineate nel supervisore.
- **Un workflow «Linee» anche qui**: la issue è una sola e sta in Tecnigrafo,
  quindi non partirebbe mai.

## Conseguenze

- Finché l'interruttore è spento non cambia chi avvia gli agenti né quando si
  unisce una pull request.
- Con la macchina accesa le issue nuove di qui partono solo se *Liberati* di
  Tecnigrafo le conta (variabile `LIBERATI_ANCHE`, di là). Finché manca, le
  avvia il responsabile a mano.
- Una fascia costa un giro di revisione in più, e una fascia ancora aperta al
  giro 3 ferma la catena per una decisione.
- Le regole della catena hanno due varianti anche qui. Un cambio dei passaggi si
  porta nei due repository.
