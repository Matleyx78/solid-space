#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 62575a3de45fd82d7fa7694a0232ae4a4158efcf
#
# Starts again a chain of the machine from a comment `/riavvia [reason]` of the
# owner, in the issue or in its pull request (docs/GUIDA-RESPONSABILE.md, A2b;
# docs/adr/0027). Run by .github/workflows/riavvia.yml.
#
# It reads the last marker of the machine on that chain (scripts/macchina.py):
# - a job in the queue, started or stopped: the same job, as a new attempt;
# - a job waiting for the CI: the machine looks at the checks again;
# - no marker: the issue has never started, its execution. The dependencies
#   are not checked: scripts/avvia.sh does it;
# - a job that is over, or an issue with `decisione`: nothing.
# It takes `ferma` away and answers with a comment that says what it sent.
#
# Environment: GH_TOKEN (the job token), GITHUB_REPOSITORY, NUMERO, BODY,
# MACCHINA_DISPATCH_TOKEN, MACCHINA_REPO, DRY_RUN=1 to only print.

from __future__ import annotations

import json
import os
import re
import sys
import urllib.error
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import catena  # noqa: E402
import macchina  # noqa: E402

HELD = "AA-Presa in carico"
COMMAND = re.compile(r"/riavvia(?:[ \t]+(.*))?$", re.IGNORECASE)


def comando(body: str) -> str | None:
    """The reason after `/riavvia` ("" without one), None when the first line
    is something else, such as "/riavviato"."""
    m = COMMAND.match((body.splitlines() or [""])[0].rstrip())
    return (m.group(1) or "").strip() if m else None


def scegli(repo: str, issue: int, pr: int | None, labels: set[str],
           markers: list[macchina.Marcatore], motivo: str) -> tuple[str, dict | str]:
    """What to do: ("lavoro", job), ("ci-finita", event) or ("niente", answer)."""
    if "decisione" in labels:
        return "niente", ("la catena aspetta una decisione. Scrivila nella issue, con un commento "
                          "che comincia con l'agente e «Decisione del responsabile:».")
    mine = [m for m in markers if m.catena == f"{repo}#{issue}"]
    motivo = motivo or "Riavvio con /riavvia."
    if not mine:
        agents = [lab.split(":", 1)[1] for lab in labels if lab.startswith("agente:")]
        if len(agents) != 1 or agents[0] not in macchina.AGENTI:
            return "niente", "la issue non ha una sola etichetta `agente:`, non so chi avviare."
        if HELD in labels:
            return "niente", (f"c'è `{HELD}` e la macchina non ha mai lavorato su questa issue. Se "
                              "nessuno ci sta lavorando, togli l'etichetta e riscrivi `/riavvia`.")
        return "lavoro", macchina.lavoro(repo, issue, pr, "esecuzione", 0, agents[0], motivo,
                                         {"riavvio": 1})
    last = mine[-1]
    if last.stato == "attesa-ci":
        return "ci-finita", {"repo": repo, "sha": last.sha, "pr": last.pr, "evento": "riavvia",
                             "run_id": 0, "conclusione": "", "annotazioni": []}
    if last.stato == "concluso":
        return "niente", (f"l'ultimo lavoro della macchina (`{last.id}`) è concluso, non c'è un lavoro "
                          "da ripetere. Il suo commento dice a chi tocca; se il passo dopo non è "
                          "partito, togli `ferma` e mandalo con `scripts/passa.sh`.")
    return "lavoro", macchina.lavoro(repo, issue, last.pr, last.ruolo, last.giro, last.agente,
                                     motivo, {"id": last.id, "riavvio": 1}, last.sha)


def ha_lavorato(repo: str, issue: int, comments: list[dict], owner: str) -> bool:
    return any(m.catena == f"{repo}#{issue}" for m in macchina.marcatori(comments, owner))


def trova(repo: str, number: int, owner: str, token: str) -> tuple[dict | None, dict | None]:
    """The issue and the open pull request of the chain, from the number of
    one of them. As in the machine: a pull request belongs to the first issue
    it closes; one that closes none (a correction of the specs) to the issue,
    among its lines "Avvia dopo il merge", whose chain wrote it."""
    def comments(n: int) -> list[dict]:
        return macchina.semplici(macchina.pages(f"/repos/{repo}/issues/{n}/comments", token))

    item = macchina.call("GET", f"/repos/{repo}/issues/{number}", token)
    if "pull_request" in item:
        body = item.get("body") or ""
        found = catena.chiude(body)[:1]
        if not found:
            here = comments(number)
            found = [n for n in catena.avvia_dopo_il_merge(body)
                     if ha_lavorato(repo, n, here, owner)][:1]
        issue = macchina.call("GET", f"/repos/{repo}/issues/{found[0]}", token) if found else None
        return issue, item
    pr = None
    for p in macchina.pages(f"/repos/{repo}/pulls?state=open", token):
        body = p.get("body") or ""
        closes = catena.chiude(body)
        mine = number in closes or (
            not closes and number in catena.avvia_dopo_il_merge(body)
            and ha_lavorato(repo, number, comments(p["number"]), owner))
        if mine and (pr is None or p["number"] > pr["number"]):
            pr = p
    return item, pr


def main() -> int:
    repo = os.environ.get("GITHUB_REPOSITORY") or macchina.REPO
    owner = repo.split("/")[0]
    token = os.environ["GH_TOKEN"]
    number = int(os.environ["NUMERO"])
    dry_run = os.environ.get("DRY_RUN") == "1"
    motivo = comando(os.environ.get("BODY", ""))
    if motivo is None:
        print("not /riavvia: nothing to do")
        return 0

    def rispondi(text: str) -> None:
        print(text)
        if not dry_run:
            macchina.call("POST", f"/repos/{repo}/issues/{number}/comments", token,
                          {"body": f"`/riavvia`: {text}"})

    item, pr = trova(repo, number, owner, token)
    if item is None:
        rispondi("questa pull request non chiude nessuna issue (`Closes #N`) e non è una "
                 "correzione scritta da una catena della macchina.")
        return 0
    issue = item["number"]
    if item["state"] != "open" or (pr and pr["state"] != "open"):
        rispondi("la issue o la pull request è chiusa, non mando niente.")
        return 0
    comments = macchina.pages(f"/repos/{repo}/issues/{issue}/comments", token)
    labels = {lab["name"] for lab in item["labels"]}
    if pr:
        comments += macchina.pages(f"/repos/{repo}/issues/{pr['number']}/comments", token)
        labels |= {lab["name"] for lab in pr["labels"]}
    comments.sort(key=lambda c: (c.get("created_at") or "", c.get("id") or 0))
    markers = macchina.marcatori(macchina.semplici(comments), owner)

    kind, data = scegli(repo, issue, pr["number"] if pr else None, labels, markers, motivo)
    print(kind, json.dumps(data, ensure_ascii=False))
    if kind == "niente":
        rispondi(data)
        return 0
    if dry_run:
        return 0
    # First the label: with `ferma` the machine leaves the job alone.
    fermi = [x["number"] for x in (item, pr)
             if x and "ferma" in {lab["name"] for lab in x["labels"]}]
    for n in fermi:
        try:
            macchina.call("DELETE", f"/repos/{repo}/issues/{n}/labels/ferma", token)
        except urllib.error.HTTPError as exc:
            if exc.code != 404:
                raise
    try:
        macchina.manda(kind, data, os.environ.get("MACCHINA_DISPATCH_TOKEN", ""))
    except macchina.Errore as exc:
        for n in fermi:
            macchina.call("POST", f"/repos/{repo}/issues/{n}/labels", token, {"labels": ["ferma"]})
        rispondi(f"niente mandato alla macchina ({exc}).")
        return 1
    tolta = "tolta `ferma`, " if fermi else ""
    if kind == "lavoro":
        # MANDATO: the mark of a job on its way (scripts/macchina.py).
        rispondi(f"{tolta}mandato alla macchina: {macchina.descrizione(data)}, tentativo nuovo."
                 f"\n\n{macchina.MANDATO}")
    else:
        rispondi(f"{tolta}la macchina riguarda la CI del commit `{(data['sha'] or '?')[:7]}`.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
