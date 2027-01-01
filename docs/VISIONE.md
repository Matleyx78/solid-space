# solid-space: visione

Perché esiste solid-space, che cosa promette e che cosa lascia per dopo. Le
decisioni definitive sono negli [ADR](adr/); qui c'è il perché.

## 1. Scopo

solid-space è il **kernel geometrico di Tecnigrafo**, il CAD libero 2D e 3D dello
stesso responsabile. Non è un prodotto a sé che compete con i motori industriali:
è la libreria su cui Tecnigrafo costruirà i vincoli parametrici e, nella sua fase
2, il modellatore 3D.

Il primo manifesto del progetto puntava a colmare il divario con **Parasolid + D-Cubed**
e **ACIS**, riscrivendo booleane, raccordi e gestione delle tolleranze. L'analisi
fatta in Tecnigrafo (`docs/VALUTAZIONI-INIZIALI.md`) dice il contrario: il vantaggio
dei motori commerciali sono decenni di casi limite risolti, non un algoritmo
segreto, e un piccolo gruppo non può rifarli. Può però fare tre cose, e farle bene.

## 2. I tre pilastri

### Solver variazionale

Risolve vincoli geometrici e dimensionali (coincidenza, parallelismo, tangenza,
quote), prima in 2D per il disegno e gli schizzi, poi in 3D per gli assiemi.

- L'interfaccia è nostra: entità, vincoli e chiavi stabili in ingresso; soluzione,
  gradi di libertà e diagnosi dei conflitti in uscita. Nessuna struttura di
  libslvs o di altri motori è visibile fuori dal componente.
- Si parte avvolgendo libslvs così com'è. Scomposizione a grafo e matrici sparse
  arrivano solo se un confronto misurato mostra che servono.

### Naming topologico stabile

È il problema che ha fatto soffrire di più i CAD liberi, e costa poco se si
progetta prima della prima estrusione e moltissimo se si aggiunge dopo.

Ogni operazione che crea o modifica elementi dà loro, in modo deterministico, un
nome che **porta la sua storia**: la lavorazione, l'entità dello schizzo e il ruolo;
per una faccia divisa, anche le pareti che tocca solo la porzione scelta e, se la
parete è la stessa, il lato, letto nel sistema di riferimento dello schizzo. Un
codice breve può servire solo come indice, non al posto del nome. I nomi sono di
solid-space: dove OCCT non li dà, li ricava lui ([DECISIONI.md](DECISIONI.md),
2027-01-01).

Vincoli, schizzi e feature puntano **solo** a questi nomi, mai a indirizzi di
memoria né a tipi di OCCT. Per il 2D la stessa idea si traduce nelle chiavi di
Tecnigrafo: handle dell'entità più ruolo (estremo, centro).

### Operazioni solide robuste

Booleane, raccordi, smussi, svuotamenti e import/export STEP, sopra OCCT. La
robustezza si ottiene con un **metodo**:

- ogni risultato è controllato prima di essere restituito;
- se un'operazione fallisce, si prova una sequenza di strategie alternative
  (riparazione della forma, tolleranza di fusione, ordine diverso, piccole
  variazioni) e si dice sempre quale è servita;
- l'utente riceve una diagnosi chiara di che cosa non è riuscito e dove;
- un archivio di casi difficili cresce a ogni difetto trovato, con valori attesi
  calcolati indipendentemente.

Le regole sono nell'[ADR 0004](adr/0004-robustezza-e-verifica.md).

## 3. Principi di lavoro

1. **Misurare prima di riscrivere.** Un modulo di OCCT si sostituisce solo con un
   ADR che porta i dati del nostro archivio di casi.
2. **A pezzi piccoli, nell'ordine in cui serve a Tecnigrafo.** I predicati
   robusti prima delle modifiche 2D; poi una fetta sottile ma completa del 3D, con
   il solver dei vincoli in parallelo; il resto con le tappe di Tecnigrafo che lo
   chiedono ([DECISIONI.md](DECISIONI.md), 2027-01-01).
3. **OCCT dietro una facciata.** Fuori dal componente `kernel` nessuno vede tipi
   di OCCT. Se un giorno servirà sostituire un solo pezzo, o un altro nucleo, si
   potrà.
4. **Ogni componente si compila da solo**, con le dipendenze minime.
5. **Una sola direzione.** Le tappe le decide il responsabile; il codice è di
   tutti, la direzione no (stesso modello di Tecnigrafo).

## 4. Il rapporto con Tecnigrafo

| Quando in Tecnigrafo | Che cosa prende da solid-space | Tappa di solid-space |
|---|---|---|
| Tappa 0.7, comandi di modifica | decisioni e costruzioni geometriche robuste del piano per intersezioni, trim, raccordi e offset (richieste #20–#23) | 0.2, chiusa (`v0.2.0`) |
| Tappa 0.8, quote, retini, blocchi | contorni e isole dei retini, righe tagliate sulla regione, tangente, arcocoseno e `hypot` deterministici, l'ellisse (richieste #214–#217) | 0.3, chiusa (`v0.3.0`) |
| Tappa 0.8.2, curve | la spline del DXF, lunghezze e aree, intersezioni e tagli, parallele e raccordi con ellissi e spline, spline per punti di passaggio (richieste #324–#328, poi #466 e #482) | 0.4, chiusa (`v0.4.0`) |
| Tappa 2.1, schizzi vincolati | `solver` con chiavi handle più ruolo, senza OCCT | quella che nascerà dalle sue richieste |
| Tappe 2.0–2.6, modellatore 3D | `kernel`, `naming`, `features` | quelle che nasceranno dalle sue richieste |

Le ultime due righe della tabella sono una previsione, non un impegno: che cosa
Tecnigrafo prende davvero, e quando, lo stabiliscono le sue richieste. Le regole
del rapporto sono nell'[ADR 0007](adr/0007-tappe-su-richiesta.md), corretto il
2026-10-29:

- a ogni tappa di Tecnigrafo che chiede qualcosa corrisponde una tappa di
  solid-space, aperta insieme a quella (punti 10–12), salvo una gemella
  anticipata, che si apre prima ([ADR 0028](adr/0028-linee.md), punto 3);
- la richiesta nasce e vive qui, in una sola issue (punto 3);
- la valutazione porta il contratto, le intestazioni pubbliche in bozza su cui
  Tecnigrafo scrive le sue schede (punto 15);
- ogni pacchetto unito è utilizzabile, e Tecnigrafo non aspetta la fine della
  tappa ma il pacchetto che gli serve (punto 16);
- la verità geometrica sta nell'archivio dei casi di solid-space, e i riferimenti
  di Tecnigrafo verificano la traduzione dalle entità alle curve e i comandi
  (punto 17).

Come Tecnigrafo incorpora la libreria lo decide il suo ADR 0030: un sottomodulo
fissato a un commit di `main`. Con la correzione decisa dal responsabile il
2026-10-29, lo aggiorna il pacchetto di Tecnigrafo che usa il pezzo nuovo, al
commit che chiude il pacchetto di solid-space.

## 5. Appendice: Non ora

Le ambizioni del primo manifesto non sono respinte: sono **rimandate in attesa di
un dato**. Un'idea esce da questa tabella solo con un ADR che porta le misure
dell'archivio di casi e una soglia dichiarata in anticipo.

| Idea | Perché non ora | Che cosa la riporterebbe nel piano |
|---|---|---|
| Topologia cellulare: partizione preventiva dello spazio in celle, booleane come scelta di celle | È un nuovo kernel B-Rep, non un miglioramento: costo di ricerca molto alto | Una classe di casi di booleana che fallisce in modo non recuperabile con le strategie di ripiego del `kernel` (ADR 0004) |
| Struttura coedge/half-edge propria al posto di quella di OCCT | Costringerebbe a riscrivere tutto ciò che sta sopra `TopoDS` | Una navigazione topologica che con OCCT è dimostrabilmente impraticabile per un'operazione necessaria |
| Motore di raccordi proprio (rolling ball, cliff edge, cuspidi, vertex blend con patch di Gregory) | Il raccordo è il punto più debole di OCCT ma anche il più difficile da rifare | Archivio con raccordi che falliscono dopo tutte le strategie alternative, e una classe ben delimitata da coprire |
| Modellazione a tolleranza rigida, snap-rounding deterministico nelle booleane | Richiede di toccare il cuore delle operazioni di OCCT | Fallimenti ripetibili attribuiti all'inflazione delle tolleranze |
| Predicati esatti dentro le decisioni topologiche delle booleane | I predicati si fanno comunque (`robust`), ma il loro uso dentro le booleane implica un'operazione propria | Come sopra, per una booleana specializzata (per esempio sui poliedri) |
| Scomposizione a grafo dei vincoli (DRP) e algebra sparsa (Eigen, SuiteSparse) | Servono per migliaia di vincoli, cioè per gli assiemi | Un benchmark in cui il solver di partenza non scala sugli schizzi o sugli assiemi reali |
| Vincoli di disuguaglianza (SQP): corse minime e massime, limiti angolari | Servono per la cinematica degli assiemi | La tappa degli assiemi di Tecnigrafo |
| Un altro nucleo al posto di OCCT | La facciata lascia la porta aperta, ma oggi non c'è un'alternativa matura in C++ | Un confronto sull'archivio di casi che favorisca nettamente un'alternativa |
| Parità con Parasolid o ACIS come obiettivo dichiarato | Non è un obiettivo misurabile né realistico per un piccolo gruppo | Nessuna: resta fuori |
