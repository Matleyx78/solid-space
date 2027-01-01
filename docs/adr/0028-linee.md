# ADR 0028: Una tappa aperta per linea

- **Stato:** Accettato
- **Data:** 2027-01-01
- **Sostituisce in parte:** [ADR 0007](0007-tappe-su-richiesta.md), punto 12 (una
  tappa aperta per progetto). Il resto dell'ADR 0007 resta valido e non cambia

## Contesto

L'ADR 0007, punto 12, ammette una sola tappa aperta per progetto. Finché vale, con
la 0.5 aperta non possono partire né la tappa che porta la base 3D, sulla linea L4,
né il risolutore dei vincoli, sulla L2. Il percorso deciso in Tecnigrafo il
2026-12-31 («tecnimech: percorso, decisioni e prove») mette invece per prima una
fetta sottile ma completa del 3D, con il risolutore in parallelo.

Il 2026-12-29 il responsabile ha diviso il lavoro dei due progetti in sei
**linee**, da L1 a L6: una linea è una fila di tappe che si seguono, e linee diverse
avanzano nello stesso momento. Lo stato è in una sola issue di Tecnigrafo, «Linee»
([Tecnigrafo#1347](https://github.com/Matleyx78/tecnigrafo/issues/1347)). Il
2026-12-31 ha deciso quando due linee possono toccare gli stessi file e quando si
libera la linea di una tappa gemella
([DECISIONI.md di Tecnigrafo](https://github.com/Matleyx78/tecnigrafo/blob/main/docs/DECISIONI.md),
«File in comune fra due linee» e «Quando si libera la linea di una tappa gemella»).
La seconda decisione chiede prima un ADR di solid-space: è questo.

## Decisione

1. **Una tappa aperta per linea**, non più una per progetto. Il limite vale per la
   tappa **in lavoro**: quando la linea si libera prima della chiusura (punto 3), la
   tappa finita resta aperta, in attesa, accanto a quella nuova. Due tappe aperte
   insieme possono avere file in comune solo se il piano della seconda li elenca e
   lega con «Dipende da» i pacchetti che li modificano, così non sono mai in lavoro
   nello stesso momento. Nei documenti dove si aggiungono solo righe basta
   aggiornare il ramo.
2. **Le richieste di una tappa successiva di Tecnigrafo** non aspettano la chiusura
   della tappa aperta, se la loro tappa sta su un'altra linea. Sulla stessa linea
   vale il punto 3.
3. **Una linea apre la tappa dopo quando la precedente è chiusa**, con versione e
   rilascio. Le eccezioni sono due:
   - **il turno dei numeri.** Le versioni si pubblicano in ordine di numero. Una
     tappa finita che aspetta solo la chiusura di una con il numero minore, su
     un'altra linea, lascia libera la sua;
   - **la gemella anticipata.** È una tappa aperta prima di quella di Tecnigrafo a
     cui corrisponde. Quando ha finito il suo lavoro e aspetta solo quella, lascia
     libera la linea se valgono tutte e tre le condizioni:
     - tutti i suoi pacchetti sono uniti, compresi banco e documenti, con la CI
       verde;
     - mancano solo le verifiche in Tecnigrafo, le prove manuali e il rilascio;
     - il responsabile lo scrive nella issue «Linee».
4. **Dopo una gemella anticipata**, gli errori della tappa in attesa passano davanti
   ai pacchetti di quella nuova. Il codice nuovo può entrare in `main` prima del
   rilascio vecchio: resta dietro un'opzione che Tecnigrafo tiene spenta, e
   Tecnigrafo continua a configurarsi e a compilarsi senza scaricare dipendenze
   nuove.
5. **La pausa tra le tappe** ferma solo la linea che chiude.
6. **Il resto dell'ADR 0007 non cambia:** ogni tappa nasce dalle richieste di una
   tappa di Tecnigrafo, e ogni pacchetto unito è utilizzabile. Del punto 12 restano
   valide le altre regole: comanda il piano di Tecnigrafo, che aspetta il singolo
   pacchetto e non la tappa; una richiesta nata a tappa aperta entra nella tappa che
   le corrisponde; le valutazioni si possono scrivere subito; una richiesta che
   blocca una tappa aperta di Tecnigrafo passa prima delle altre.

## Alternative considerate

- **Una sola tappa aperta per progetto**, com'era: terrebbe fermo il 3D fino alla
  chiusura della 0.5.
- **La sola chiusura effettiva**, senza l'eccezione della gemella anticipata: il
  risolutore dei vincoli aspetterebbe la 0.8.4 e la 0.8.5 di Tecnigrafo senza un
  motivo tecnico.

## Conseguenze

- Accettate le loro valutazioni, la base 3D può partire con la 0.5 aperta, e il
  risolutore dei vincoli senza aspettare il rilascio della 0.5, ma solo con tutte e
  tre le condizioni della gemella anticipata (punto 3).
- Chi lavora trova più tappe aperte insieme: la tappa di un pacchetto si legge nel
  titolo della sua issue, e la linea nella sua etichetta.
- Chi apre una tappa confronta il suo piano con quelli delle tappe già aperte, per
  trovare i file in comune.
- Il tag di una tappa in attesa può contenere codice, spento, della tappa dopo.
- `SOLID_SPACE_BUILD_KERNEL` ([ADR 0006](0006-build-ci-e-sottomoduli.md), punto 1),
  che Tecnigrafo tiene spenta, copre `kernel` e `features` ma non `solver`. Come
  tenere spento il lavoro sul risolutore (punto 4) lo decide la sua valutazione.
- Cambiano la [ROADMAP](../ROADMAP.md), [AGENTS.md](../../AGENTS.md), il
  [modello di tappa](../tappe/0000-modello.md) e gli altri documenti che davano per
  scontata una sola tappa aperta.
