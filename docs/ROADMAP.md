# Roadmap

solid-space cresce per **tappe**, e ogni tappa nasce dalle **richieste di una
tappa di Tecnigrafo** ([ADR 0007](adr/0007-tappe-su-richiesta.md)): quando una
tappa di Tecnigrafo ha bisogno di qualcosa, Tecnigrafo lo chiede e qui si decide
come soddisfarlo. A ogni tappa di Tecnigrafo che chiede qualcosa corrisponde una
sola tappa di solid-space, che raccoglie tutte le sue richieste («solid-space 0.2
per Tecnigrafo 0.7»). Non ci sono tappe pianificate in anticipo. Ogni tappa ha un
obiettivo, confini precisi e criteri di chiusura verificabili. Le tappe si
percorrono per **linee**, e in ogni linea ne è aperta al più una, salvo una tappa
finita che aspetta solo la chiusura ([ADR 0028](adr/0028-linee.md)).

Le tappe le definisce e le pubblica il responsabile del progetto. Chi contribuisce
lavora **solo** sui pacchetti di una tappa aperta.

## Stato

| Tappa | Versione | Per la tappa di Tecnigrafo | Componente | Obiettivo | Nata da | Stato |
|---|---|---|---|---|---|---|
| 1 | 0.1 | — | tutti | Fondamenta: documenti, ADR, scheletro CMake, CI, sistema di verifica | fondamenta ([ADR 0001](adr/0001-scopo-e-confini.md)) | **chiusa** ([scheda](tappe/0.1-fondamenta.md), [note di rilascio](rilasci/0.1.md), [milestone v0.1](https://github.com/Matleyx78/solid-space/milestone/1), issue #4–#7 chiuse) |
| 2 | 0.2 | 0.7, comandi di modifica | `robust`, `geom2d` ([ADR 0008](adr/0008-componente-geom2d.md)) | Le decisioni e le costruzioni geometriche del piano che chiede la tappa 0.7 di Tecnigrafo | richieste #20, #21, #22 e #23 | **chiusa** ([scheda e piano](tappe/0.2-geometria-del-piano.md), [note di rilascio](rilasci/0.2.md), [milestone v0.2](https://github.com/Matleyx78/solid-space/milestone/2), tutte le issue chiuse) |
| 3 | 0.3 | 0.8, quote, retini, blocchi | `robust`, `geom2d` | Contorni e isole dei retini, righe tagliate sulla regione, tangente, arcocoseno e `hypot` deterministici, l'ellisse | richieste #214, #215, #216 e #217 | **chiusa** il 2026-11-20 ([scheda e piano](tappe/0.3-regioni-ed-ellisse.md), [note di rilascio](rilasci/0.3.md), [milestone v0.3](https://github.com/Matleyx78/solid-space/milestone/3), issue #222 e #234–#261 chiuse; prestazioni nella [#304](https://github.com/Matleyx78/solid-space/issues/304), con i pacchetti [fuori tappa](tappe/0.3-prestazioni.md)) |
| 4 | 0.4 | 0.8.2, curve | `geom2d` | La spline del DXF nel piano: significato, scelta, pezzi, nodi e grado; spline per punti di passaggio e unione in una spline; intersezioni e tagli con ellissi e spline; lunghezze e aree; parallele, tangenti e raccordi | richieste #324, #325, #326, #327 e #328; a tappa aperta la #466 e la #482, e il difetto #486 | **chiusa** il 2026-12-12, tag `v0.4.0` ([scheda e piano](tappe/0.4-spline-e-curve-libere.md), [note di rilascio](rilasci/0.4.md), [milestone v0.4](https://github.com/Matleyx78/solid-space/milestone/4), issue #367–#409, #469, #470, #483, #484, #487 e #488 chiuse; revisione del contratto [#333](https://github.com/Matleyx78/solid-space/issues/333) e proposte di metodo [#443](https://github.com/Matleyx78/solid-space/issues/443) chiuse; prove manuali e banco delle prestazioni al termine delle 0.8.x di Tecnigrafo) |
| 5 | 0.5 | 0.8.5, blocchi e retini con lati curvi | `geom2d` | Regioni, contorni e righe dei retini con anelli di ellissi e spline | richiesta [#329](https://github.com/Matleyx78/solid-space/issues/329) | **aperta** il 2026-12-30, linea L2 ([scheda e piano](tappe/0.5-retini-con-lati-curvi.md), [milestone v0.5](https://github.com/Matleyx78/solid-space/milestone/5), issue #514–#532; revisione del contratto [#505](https://github.com/Matleyx78/solid-space/issues/505) chiusa; proposte di metodo [#533](https://github.com/Matleyx78/solid-space/issues/533)): gemella anticipata, si chiude insieme alla 0.8.5 di Tecnigrafo ([DECISIONI.md](DECISIONI.md), 2026-12-12) |

Lo stato delle singole richieste (in valutazione, in lavoro, soddisfatte) non si
scrive qui: si legge nel Project «Tecnigrafo» del responsabile, che raccoglie
issue e pull request dei due repository, e nelle issue con l'etichetta
`richiesta`. I numeri di versione si assegnano in ordine di nascita (0.2, 0.3, …)
e non indicano un componente.

## Regole delle tappe

### Come nasce una tappa

1. **Richieste.** Quando prepara il piano di una tappa, o mentre la percorre,
   Tecnigrafo incontra un bisogno; il responsabile, o un agente di Tecnigrafo a
   cui lui lo chiede, apre qui una issue `richiesta` con il modulo
   ([modello](richieste/0000-modello.md)). La richiesta dice di che cosa c'è
   bisogno, non come soddisfarlo, e vive solo qui.
2. **Valutazione con contratto.** Per ogni richiesta si scrive l'ADR di
   valutazione ([modelli](adr/0000-modello-valutazione.md)), che sceglie un solo
   esito: OCCT basta così com'è, OCCT va corretto o migliorato, serve un pezzo
   nostro, oppure il bisogno non spetta a solid-space. Con gli esiti 2 e 3 la
   stessa pull request porta le intestazioni pubbliche in bozza: accettate,
   diventano il contratto su cui Tecnigrafo scrive le sue schede (ADR 0007,
   punto 15).
3. **Scheda e piano.** Le richieste con esito 1, 2 o 3 della stessa tappa di
   Tecnigrafo entrano in una sola tappa: la sua scheda rimanda agli ADR, il piano
   elenca i pacchetti.
4. **Revisione del contratto.** Appena le valutazioni sono accettate, il
   pacchetto `[X.Y-C]` controlla il contratto con la lista di
   [CONTRATTI.md](CONTRATTI.md) e ne chiude i buchi, anche con la tappa in
   preparazione. Tecnigrafo scrive le schede che usano il contratto dopo questa
   revisione.
5. **Apertura.** Servono sempre due cose: le valutazioni accettate e la linea
   libera. La linea è libera quando la tappa precedente della stessa linea è chiusa,
   o per un'eccezione dell'[ADR 0028](adr/0028-linee.md), punto 3. Da quel momento
   la tappa avanza insieme a quella di Tecnigrafo; una gemella anticipata comincia
   prima ([DECISIONI.md](DECISIONI.md), 2026-12-12).

### Stati

- **In preparazione**: esistono le richieste e se ne scrivono le valutazioni con
  il contratto, la scheda e il piano, e si rivede il contratto (`[X.Y-C]`). Non
  si scrive codice, a parte le intestazioni in bozza del contratto e le loro
  correzioni.
- **Aperta**: la scheda è pubblicata con l'elenco dei pacchetti. È l'unica tappa
  della sua linea su cui si lavora: se la linea si è liberata prima della chiusura,
  quella finita resta aperta in attesa, e se ne correggono solo gli errori. La tappa
  di Tecnigrafo a cui corrisponde è aperta nello stesso tempo, salvo una gemella
  anticipata ([ADR 0028](adr/0028-linee.md), punto 3).
- **Chiusa**: tutti i criteri sono verificati. Il documento della tappa diventa
  storia e non si modifica.

### Aprire una tappa

Solo il responsabile, e solo dopo aver chiuso la precedente della stessa linea,
salvo le eccezioni dell'[ADR 0028](adr/0028-linee.md), punto 3: completa la scheda
(`docs/tappe/X.Y-nome.md`) e il piano a partire dagli ADR di valutazione, scrive e
accetta gli ADR che servono, elenca i pacchetti e aggiorna la tabella. Se la tappa
realizza intestazioni del contratto, il primo pacchetto è la loro revisione,
`[X.Y-C]`, da cui dipendono i riferimenti e il lavoro che le toccano
([CONTRATTI.md](CONTRATTI.md)). Una
richiesta che nasce mentre la tappa di Tecnigrafo è in corso entra nella tappa
aperta che le corrisponde, dopo la sua valutazione, con una riga in
"Modifiche al piano".

### Durante la tappa

Ogni pacchetto unito è utilizzabile: `main` è sempre verde, e Tecnigrafo può
fissare la sua copia di solid-space al commit che chiude il pacchetto che gli
serve, senza aspettare la fine della tappa. La pull request del pacchetto elenca
in «Sblocca:» le issue di Tecnigrafo che sblocca (ADR 0007, punto 16).

### Chiudere una tappa

Tutti i pacchetti sono uniti, tutti i criteri verificati uno per uno (il «quando è
soddisfatta» di ogni richiesta è uno di essi), i test passano sui tre sistemi
operativi senza avvisi. Si aggiorna la tabella e si crea il tag `vX.Y.0`; il
responsabile controlla dal lato di Tecnigrafo i criteri delle richieste ancora
aperte e ne chiude le issue. La pull request di chiusura della tappa gemella di
Tecnigrafo porta il suo sottomodulo a quel tag ([DECISIONI.md](DECISIONI.md),
2026-11-21).

Le versioni si pubblicano **in ordine di numero**: se una tappa finisce quando una
con il numero minore, su un'altra linea, non è ancora chiusa, la sua chiusura
aspetta, e intanto la sua linea è libera ([ADR 0028](adr/0028-linee.md), punto 3).

Dopo la chiusura viene la **pausa tra le tappe**: con la linea ferma, il
responsabile decide le idee aperte, le proposte di metodo e le correzioni dei
documenti, che una pull request di soli documenti per repository applica (guida
del responsabile, in Tecnigrafo:
[GUIDA-RESPONSABILE.md](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/GUIDA-RESPONSABILE.md),
B13). Solo dopo, se ci sono richieste di una tappa successiva di Tecnigrafo, si
prepara la tappa successiva della linea, salvo le eccezioni
dell'[ADR 0028](adr/0028-linee.md), punto 3. Le altre linee non si fermano.

### Cosa si può fare fuori dalle tappe aperte

- correggere errori delle tappe chiuse;
- migliorare documentazione e test;
- scrivere l'ADR di valutazione di una richiesta in attesa, con il suo contratto
  (non la sua scheda né i suoi pacchetti);
- proporre idee (una issue *Idea*): si discutono, non si implementano.

## Decisioni

Le decisioni del responsabile che cambiano le regole o le tappe, in ordine di
data, sono in [DECISIONI.md](DECISIONI.md).
