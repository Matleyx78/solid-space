# Pacchetto di riferimenti

Si legge insieme al nucleo, [AGENTS.md](../../AGENTS.md), quando la issue ha
l'etichetta `riferimenti` o il titolo `[X.Y-RN]`, oppure quando il lavoro tocca
`tests/corpus/`. Le etichette degli agenti sono in [pacchetto.md](pacchetto.md),
«Le etichette degli agenti». Le sezioni portano i titoli che avevano in AGENTS.md.

Per "il prossimo pacchetto di riferimenti" valgono le condizioni 1–3 e 5 di
[pacchetto.md](pacchetto.md) ("Se ti chiedono di prendere il prossimo
pacchetto"), sulle issue con l'etichetta `riferimenti`. Un pacchetto di
riferimenti per sessione: il successivo si prende in una nuova sessione.

## Robustezza e verifica

Un pacchetto che cambia il comportamento geometrico è finito quando i test
confermano casi di verifica scritti **prima** da un agente o da una persona
**diversi** da chi scrive il codice ([ADR 0004](../adr/0004-robustezza-e-verifica.md)).
Chi scrive il codice segue [pacchetto.md](pacchetto.md) ("In un pacchetto di
lavoro").

### Se scrivi i casi di riferimento

- Ricava i valori attesi da calcoli a mano, da aritmetica esatta o da file
  pubblici. **Mai eseguendo solid-space**: registreresti il suo comportamento,
  errori compresi.
- Per ogni file preso dal web registra in `sorgenti.json` indirizzo, versione,
  hash SHA-256 e licenza, compatibile con la GPLv3 e ridistribuibile. Nel dubbio,
  non usare il file e scrivilo nella pull request.
- Aggiungi i casi limite: valori nulli, punti coincidenti o quasi allineati,
  facce tangenti, spessori minimi.
- Se il contratto non determina il valore atteso di un caso, non sceglierlo tu:
  fermati come dice AGENTS.md, "Quando fermarsi" («Un buco nel contratto»).
- Prima della pull request rileggi ogni valore atteso contro il contratto (le
  intestazioni e gli ADR della scheda) e scrivi nella pull request di averlo
  fatto: la CI controlla la forma dei casi, non il loro significato
  ([DECISIONI.md](../DECISIONI.md), 2026-12-12).
- Una pull request che tocca solo casi di riferimento (o anche documenti e
  commenti) non si compila in locale: la verifica la fa la CI
  ([DECISIONI.md](../DECISIONI.md), 2026-11-03).
- Nella descrizione della pull request scrivi la riga
  `Avvia dopo il merge: #<issue del lavoro>`, una per ogni pacchetto di lavoro
  che i tuoi casi sbloccano: al merge il pacchetto parte da solo, se non
  aspetta altro ([catena.md](catena.md), "Dopo il merge"). Nella catena, con
  la CI verde la pull request prende l'etichetta `pronta`: i riferimenti li
  rivede il responsabile.
