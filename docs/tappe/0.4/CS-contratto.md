# [0.4-CS] Revisione del contratto

- **Tappa:** 0.4, per Tecnigrafo 0.8.2 — [piano](../0.4-spline-e-curve-libere.md)
- **Issue:** [#333](https://github.com/Matleyx78/solid-space/issues/333)
  (chiusa)
- **Agente:** codex (revisione); claude (correzioni, PR #365)
- **Difficoltà:** impegnativa
- **Modello e impegno:** forte, alto
- **Dipende da:** valutazioni #330, #331 e #332, già unite
- **Contratto:** `spline.hpp`, `arc_length.hpp`, `any_curve.hpp`,
  `free_offset.hpp`, `any_tangency.hpp`, `spline_fit.hpp`
- **Riferimenti:** i casi di verifica spettano ai pacchetti della tappa

La issue contiene il verbale della revisione delle sei intestazioni, svolta
secondo [CONTRATTI.md](../../CONTRATTI.md), e le issue dei buchi #335–#364.
Le decisioni del responsabile
([commento nella #333](https://github.com/Matleyx78/solid-space/issues/333#issuecomment-7325170650);
[DECISIONI.md](../../DECISIONI.md), 2026-12-01, «Correzioni del contratto
della tappa 0.4») sono applicate dalla
[PR #365](https://github.com/Matleyx78/solid-space/pull/365), commit
`5ea4b19`: intestazioni, riga **Corretto:** degli ADR 0019–0023 e prova delle
firme `tests/geom2d/any_curve_contract_test.cpp`.

## Modifiche al piano

- **2026-12-01 — Correzioni dopo la revisione #333.** Le schede di lavoro e di
  riferimenti della 0.4 che realizzano o usano il contratto dipendono da CS e
  recepiscono le intestazioni del commit `5ea4b19`: gli ingressi fuori
  dall'uso reale (#337, #338, #340, #341, #345, #349, #353, #356, #357, #360,
  #364) con la scelta più semplice scritta nelle intestazioni; `onSameEllipse`
  con `<=` (#346); la scelta consigliata per #335, #336, #339, #342, #343,
  #344, #347, #348, #350, #351, #352, #354, #355, #358, #359, #361, #362 e
  #363, con `tangentsFrom` e `perpendicularFeet` che restituiscono
  `SplineSolutions` (#350). Voce riportata nel piano della tappa (sezione 8).
