# ADR 0027: La macchina della catena anche in solid-space

- **Stato:** Proposto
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
6. **I posti sono in comune.** I runner sono tre per i due repository, e il
   conto sta in Tecnigrafo, dove sta anche la issue «Linee». Finché quel conto
   non comprende solid-space, con la macchina accesa *Dopo il merge* e
   *Liberati* non fanno primi avvii da soli: scrivono nel log le issue libere,
   che il responsabile avvia a mano. Le catene già aperte riprendono. Quando il
   conto è pronto, una pull request cambia la costante `POSTI_IN_COMUNE` di
   `scripts/liberati.py`.
7. **Dipendenze fra i repository.** A ogni merge di qui *Dopo il merge* avvia
   *Liberati* di Tecnigrafo, che scrive la riga del sottomodulo e avvia il
   pacchetto liberato (decisioni del 21 dicembre 2026,
   [Tecnigrafo#1174](https://github.com/Matleyx78/tecnigrafo/issues/1174)). Usa
   il segreto `LIBERATI_TOKEN`, che può solo avviare i workflow di Tecnigrafo;
   se manca, lo dice un avviso e il pacchetto aspetta il giro successivo.
8. **Le richieste** restano fuori dalla macchina: le apre e le valuta il
   responsabile (ADR 0007).

## Da decidere prima di accendere

Tre punti in cui le regole di qui e la macchina non coincidono. Finché sono
aperti `MOTORE_CATENA` resta `github`.

- **La classe [fascia].** Qui una revisione può avere solo segnalazioni
  [fascia], che tornano all'esecutore senza un altro giro
  ([revisione.md](../agenti/revisione.md)). La macchina conta solo [bloccante],
  [decisione] e [facoltativa]: metterebbe `pronta` senza far correggere la
  fascia.
- **La riga dell'impegno.** La macchina legge `**Impegno:**`; le issue di qui
  hanno `**Modello e impegno:**`. Senza la riga che conosce, sceglie dalla
  difficoltà, anche quando il piano dice un impegno diverso.
- **La fine della revisione del contratto.** La revisione `[X.Y-CS]` finisce con
  un verbale nella issue, senza pull request. La macchina la considera finita
  solo se la issue porta `pronta`, e nessuna regola di qui dice chi la mette:
  oggi la prenderebbe per un lavoro incompleto.

## Alternative considerate

- **Aspettare i posti in comune prima di portare gli script**: lascerebbe
  solid-space senza macchina anche per le catene avviate a mano.
- **Dividere i tre posti fra i due repository** con due valori di
  `LIMITE_CATENE`: un posto vuoto da una parte non servirebbe all'altra, e
  l'ordine delle linee non varrebbe fra i due.
- **Contare qui le catene di Tecnigrafo**: due conti della stessa cosa in due
  repository.
- **Un workflow «Linee» anche qui**: la issue è una sola e sta in Tecnigrafo,
  quindi non partirebbe mai.

## Conseguenze

- Finché l'interruttore è spento non cambia chi avvia gli agenti né quando si
  unisce una pull request.
- Con la macchina accesa e i posti non ancora in comune, il responsabile avvia a
  mano ogni issue nuova, e deve badare lui a non superare i tre lavori fra i due
  repository. Un lavoro in più non si perde: aspetta un runner.
- Le regole della catena hanno due varianti anche qui. Un cambio dei passaggi si
  porta nei due repository.
