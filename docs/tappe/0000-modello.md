# Tappa X.Y — Titolo

- **Stato:** in preparazione | aperta | chiusa
- **Linea:** L1 | L2 | L3 | L4 | L5 | L6
- **Componente:** uno o più componenti, oppure "tutti"
- **Per la tappa di Tecnigrafo:** X.Y
- **Nasce da:** richieste #…, #…, ciascuna con il suo [ADR NNNN](../adr/NNNN-titolo-breve.md) di valutazione
- **Milestone GitHub:** `vX.Y`
- **Apertura:** AAAA-MM-GG — **Chiusura:** AAAA-MM-GG

<!--
Una tappa raccoglie le richieste di una tappa di Tecnigrafo, ciascuna con il suo
ADR di valutazione (ADR 0007, punto 10). Una tappa "in preparazione" compila solo le sezioni 1-4 (la scheda),
ricavandole dall'ADR. All'apertura il responsabile aggiunge le sezioni 5-8 (il
piano dettagliato).
La scheda della tappa 0.1 è anteriore a questo modello e non nasce da una
richiesta: si allinea quando se ne scrive il piano.
-->

## 1. Obiettivo

Cosa sarà possibile fare alla fine della tappa, in una o due frasi, dal punto di
vista di chi usa la libreria (Tecnigrafo o un altro programma).

## 2. Confini

**Dentro:** l'elenco esatto di ciò che la tappa realizza.

**Fuori:** ciò che sembra collegato ma appartiene ad altre tappe (indicare quale).

## 3. Criteri di chiusura

Verificabili, uno per riga, con casella da spuntare alla chiusura.

- [ ] …

## 4. Progetto di massima

Componenti coinvolti, nuove classi principali, ADR da scrivere, rischi. La
valutazione della richiesta sta nel suo ADR: qui si rimanda, senza ripeterla.

## 5. Prerequisiti

Tappe chiuse e ADR accettati da cui questa dipende.

## 6. Pacchetti di lavoro

Ogni pacchetto è **una pull request**. I pacchetti senza dipendenze tra loro si
possono fare in parallelo; due pacchetti che toccano gli stessi file sono legati
da "Dipende da" ([LAVORO-IN-PARALLELO.md](../LAVORO-IN-PARALLELO.md),
"Preparare il piano").

Un pacchetto che cambia il comportamento geometrico ha anche un pacchetto di
riferimenti `RN`, scritto da un altro agente e unito prima del lavoro
([ADR 0004](../adr/0004-robustezza-e-verifica.md)). La sua issue si cita in
"Dipende da".

Se la tappa realizza intestazioni del contratto, la **prima riga** è il pacchetto
`C`, revisione del contratto ([CONTRATTI.md](../CONTRATTI.md)), di un agente
diverso da chi ha scritto gli ADR. Tutti i pacchetti di riferimenti e di lavoro
che realizzano o usano quelle intestazioni lo citano in "Dipende da", e la loro
scheda le elenca nella riga **Contratto:**.

Questa sezione contiene **solo la tabella**: ogni pacchetto ha una sua **scheda**
in `docs/tappe/X.Y/PN-<nome>.md` (modello in
[0000-pacchetto.md](0000-pacchetto.md)), e la sua issue la cita. Così un agente
legge la scheda del suo pacchetto e non tutto il piano. Le regole per dividere il
lavoro sono in [LAVORO-IN-PARALLELO.md](../LAVORO-IN-PARALLELO.md), sezione
"Preparare il piano".

| Pacchetto | Scheda | Issue | Dipende da | Riferimenti | Difficoltà | Agente | Modello | Impegno |
|---|---|---|---|---|---|---|---|---|
| C Revisione del contratto | [C](X.Y/C-contratto.md) | #… | — | non servono: non cambia il comportamento | impegnativa | codex | forte | alto |
| P1 Titolo | [P1](X.Y/P1-nome.md) | #… | C (#…) | R1 (codex) / non servono: motivo | facile / media / impegnativa | claude / codex | leggero / medio / forte | basso / medio / alto |

L'**ordine delle righe** è l'ordine in cui gli agenti prendono "il prossimo
pacchetto" (AGENTS.md). Le issue di riferimenti `[X.Y-RN]` hanno una riga
ciascuna, prima del loro pacchetto di lavoro; i riferimenti di un pacchetto li
scrive l'altro agente, che poi ne rivede la pull request (Codex per i pacchetti
di Claude, Claude per quelli di Codex).

**Onde.** Le righe si raggruppano in onde di pacchetti indipendenti, fino a
**8** per onda come obiettivo, senza obbligo. L'**onda 0**, subito dopo la
revisione del contratto, contiene gli strumenti che le prove a secco hanno
trovato mancanti (formato del corpus, validatore) e i **pacchetti
trasversali**: vanno in testa, e gli RS che li usano li citano in "Dipende da".
Un trasversale in coda solo con il motivo e l'elenco dei casi da aggiornare,
qui sotto la tabella; mai in mezzo
([LAVORO-IN-PARALLELO.md](../LAVORO-IN-PARALLELO.md), "Preparare il piano").

**Motivi, sotto la tabella.** Una riga per ogni pacchetto che resta
impegnativo (perché la fascia forte serve lì) e una per ogni divisione (supera
la misura; toglie una parte da una catena di file comuni o fa partire prima un
pacchetto che Tecnigrafo aspetta; separa le decisioni dal codice). Regole in
[LAVORO-IN-PARALLELO.md](../LAVORO-IN-PARALLELO.md), «Pacchetti leggeri» e
«Modello e impegno».

**File comuni.** I file che più pacchetti toccano nello stesso periodo (di norma
i `CMakeLists.txt` e `AGENTS.md`): ognuno aggiunge solo le sue righe, in ordine
alfabetico, e chi arriva dopo si aggiorna. Si elencano qui e si ripetono nelle
schede che li toccano.

**File in comune con altre tappe aperte.** Se un'altra tappa è già aperta,
qui si elencano i file che i due piani toccano, e i pacchetti che li modificano si
legano con "Dipende da". Nei documenti dove si aggiungono solo righe basta aggiornare
il ramo ([ADR 0028](../adr/0028-linee.md), punto 1).

## 7. Prova manuale

Passi da eseguire a mano prima della chiusura, su ogni sistema operativo che la
CI non copre o che richiede un controllo a occhio.

## 8. Modifiche al piano

Cambiamenti decisi durante la tappa, con data e motivo.
