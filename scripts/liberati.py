#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo scripts/liberati.py (pull request #1205)
#
# The issues that a merge frees (docs/agenti/catena.md, "Dopo il merge";
# docs/adr/0018; Tecnigrafo docs/DECISIONI.md, 2026-11-28, Catena 7). Run by
# .github/workflows/dopo-il-merge.yml after the lines "Avvia dopo il merge".
#
# An open issue is freed by the merge of a pull request when:
# - it has an agente:claude or agente:codex label;
# - one of the issues of its "**Dipende da:**" or "**Riferimenti:**" lines is
#   one the pull request closes (Closes #N);
# - all the issues of those lines in this repository are now closed (the ones
#   of another repository, owner/repo#N, are checked by scripts/avvia.sh);
# - it is not held (AA-Presa in carico), it has no start or "Presa in carico"
#   comment of the owner's account and no open pull request names it.
#
# At most LIMITE (default 8) chains are open at once: open pull requests not
# yet `pronta`, plus held issues without a pull request. The freed issues
# beyond the limit are printed as "oltre", to start by hand with
# scripts/avvia.sh.
#
#     python3 scripts/liberati.py <pr> [already started...]
#
# The issues already started are the ones of the lines "Avvia dopo il merge".
# They take a place each, except the ones that still wait for another issue:
# scripts/avvia.sh did not start them.
#
# With --tutte (the hourly run of .github/workflows/liberati.yml, and the
# merge of the opening of a stage; docs/DECISIONI.md, 2026-12-12;
# pistes 4 and 10 of Tecnigrafo#1197) it takes every open issue of an open milestone that is
# free, not only the ones a merge freed: also an issue whose last dependency
# was closed in another repository. There the
# dependencies of other repositories must be closed too, and the issue must
# not wait for the owner (`decisione`, `ferma`, `avvia-da-chat`).
# scripts/avvia.sh checks them again.
#
#     python3 scripts/liberati.py --tutte
#
# With the machine of the chain (MOTORE_CATENA=locale; docs/adr/0027) no issue
# starts from here for the first time. The places of the machine are one set for
# Tecnigrafo and solid-space, and one script gives them out: Liberati of
# Tecnigrafo, in the order of the lines of work (Tecnigrafo#1357). This script
# only prints the free issues, for the log, as "trattenute", and the ones of a
# line off (scripts/linee.py) as "spente". The owner can start one by hand with
# scripts/avvia.sh or /riavvia. An issue has started also when a job was sent to
# the machine or the machine wrote about it (scripts/macchina.py). Without the
# machine the lines are not read: they are a reminder
# (docs/LAVORO-IN-PARALLELO.md, "Le linee").
#
#     python3 scripts/liberati.py --ammesse [N...]
#
# prints, of the issues of the lines "Avvia dopo il merge", the ones to start:
# all of them, and with the machine only the chains already open, such as a
# package that stopped and waited for a correction.
#
# Prints JSON: {"avvia": [N, ...], "oltre": [N, ...]}, with the machine also
# "trattenute" and "spente"; --ammesse prints the numbers. Environment:
# GH_TOKEN (or GITHUB_TOKEN), GITHUB_REPOSITORY, LIMITE, MOTORE_CATENA.

from __future__ import annotations

import json
import os
import re
import sys
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import catena  # noqa: E402
import linee  # noqa: E402
import macchina  # noqa: E402

API = "https://api.github.com"
HELD = "AA-Presa in carico"
AGENTS = {"agente:claude", "agente:codex"}
DEP_LINE = re.compile(r"^\*\*(?:Dipende da|Riferimenti):\*\*(.*)$", re.MULTILINE)
SAME_REPO = re.compile(r"(?<![\w./-])#(\d+)")
OTHER_REPO = re.compile(r"([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)#(\d+)")
WAITING = {"decisione", "ferma", "avvia-da-chat"}
STARTED = re.compile(r"^\s*@(?:claude|codex)\b|Presa in carico", re.IGNORECASE | re.MULTILINE)


def dipendenze(body: str) -> list[int]:
    """The issues of this repository named in the dependency lines."""
    out: list[int] = []
    for line in DEP_LINE.findall(catena.fuori_dal_codice(body or "")):
        for n in SAME_REPO.findall(line):
            if int(n) not in out:
                out.append(int(n))
    return out


def esterne(body: str) -> list[tuple[str, int]]:
    """The issues of other repositories named in the dependency lines."""
    out: list[tuple[str, int]] = []
    for line in DEP_LINE.findall(catena.fuori_dal_codice(body or "")):
        for repo, n in OTHER_REPO.findall(line):
            if (repo, int(n)) not in out:
                out.append((repo, int(n)))
    return out


def tutte_libere(aperte: list[dict]) -> list[int]:
    """--tutte: the open issues of an open milestone with an agent, not held
    nor waiting for the owner, whose dependencies in this repository are all
    closed (or that have none), sorted."""
    numeri_aperti = {r["number"] for r in aperte}
    out = []
    for r in aperte:
        if "pull_request" in r or (r.get("milestone") or {}).get("state") != "open":
            continue
        labels = {lab["name"] for lab in r["labels"]}
        if not labels & AGENTS or HELD in labels or labels & WAITING:
            continue
        if any(n in numeri_aperti for n in dipendenze(r.get("body") or "")):
            continue
        out.append(r["number"])
    return sorted(out)


def candidati(aperte: list[dict], chiuse: set[int]) -> list[int]:
    """The open issues (as the REST API lists them, pull requests included)
    freed by closing `chiuse`, sorted. Starts and linked pull requests are
    checked afterwards, with the comments."""
    numeri_aperti = {r["number"] for r in aperte}
    out = []
    for r in aperte:
        if "pull_request" in r:
            continue
        labels = {lab["name"] for lab in r["labels"]}
        if not labels & AGENTS or HELD in labels:
            continue
        deps = dipendenze(r.get("body") or "")
        if not set(deps) & chiuse:
            continue
        if any(n in numeri_aperti for n in deps):
            continue
        out.append(r["number"])
    return sorted(out)


def in_attesa(aperte: list[dict], numeri: list[int], pronta=lambda n: True) -> set[int]:
    """The issues of `numeri` that scripts/avvia.sh does not start, because
    they wait for another issue: an open one of this repository, or one of
    another repository (`pronta(n)` False)."""
    corpi = {r["number"]: r.get("body") or "" for r in aperte}
    return {n for n in numeri
            if any(d in corpi for d in dipendenze(corpi.get(n, ""))) or not pronta(n)}


def catene_aperte(aperte: list[dict]) -> int:
    """Open pull requests not yet `pronta`, plus held issues that no open pull
    request names."""
    nominate = set()
    count = 0
    for r in aperte:
        if "pull_request" in r:
            nominate.update(catena.collegate(r.get("body") or ""))
            if "pronta" not in {lab["name"] for lab in r["labels"]}:
                count += 1
    for r in aperte:
        if "pull_request" not in r and r["number"] not in nominate \
                and HELD in {lab["name"] for lab in r["labels"]}:
            count += 1
    return count


def scegli(aperte: list[dict], chiuse: set[int] | None, gia: list[int], avviata, limite: int,
           pronta=lambda n: True, posto=None) -> dict:
    """The freed issues to start now and the ones beyond the limit. `gia` are
    the issues of the lines "Avvia dopo il merge", already started if they do
    not wait for another issue (in_attesa); `avviata(n)` is True when issue n
    has a start or "Presa in carico" comment. With `chiuse` None (--tutte)
    every free issue counts, if `pronta(n)` (its dependencies in other
    repositories closed). `posto(n)` is the precedence of issue n among
    the lines of work, None when its line is off; without `posto` there are no
    lines."""
    nominate = set()
    for r in aperte:
        if "pull_request" in r:
            nominate.update(catena.collegate(r.get("body") or ""))
    base = tutte_libere(aperte) if chiuse is None else candidati(aperte, chiuse)
    liberate = set(base)
    if posto is not None and chiuse is not None:
        base = sorted(liberate | set(tutte_libere(aperte)))
    liberi = [n for n in base
              if n not in gia and n not in nominate and not avviata(n) and pronta(n)]
    partite = len(gia) - len(in_attesa(aperte, gia, pronta))
    posti = max(0, limite - catene_aperte(aperte) - partite)
    if posto is None:
        return {"avvia": liberi[:posti], "oltre": liberi[posti:]}
    accese = sorted((n for n in liberi if posto(n) is not None), key=lambda n: (posto(n), n))
    out = {"avvia": accese[:posti], "oltre": accese[posti:],
           "spente": [n for n in liberi if posto(n) is None]}
    return {k: [n for n in v if n in liberate] for k, v in out.items()}


def trattieni(out: dict) -> dict:
    """The answer of scegli with the machine: every issue it found free has
    never started, and Liberati of Tecnigrafo chooses the first starts."""
    return {**out, "avvia": [], "oltre": [], "trattenute": sorted(out["avvia"] + out["oltre"])}


def ammesse(numeri: list[int], avviata, locale: bool = False) -> list[int]:
    """--ammesse: the issues of `numeri` to start: all of them, and with the
    machine (`locale`) only the ones already started."""
    return [n for n in numeri if not locale or avviata(n)]


def call(path: str, token: str):
    req = urllib.request.Request(f"{API}/{path}", headers={
        "Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req) as resp:
        return json.loads(resp.read() or "null")


def main(argv: list[str]) -> int:
    tutte = argv[1:] == ["--tutte"]
    solo_ammesse = argv[1:2] == ["--ammesse"]
    numeri = argv[2:] if solo_ammesse else argv[1:]
    if not tutte and (not all(n.isdigit() for n in numeri) or not (numeri or solo_ammesse)):
        print(f"usage: {argv[0]} <pr> [already started...] | --tutte | --ammesse [N...]",
              file=sys.stderr)
        return 2
    if solo_ammesse and not numeri:
        return 0
    repo = os.environ.get("GITHUB_REPOSITORY", "Matleyx78/solid-space")
    token = os.environ.get("GH_TOKEN") or os.environ["GITHUB_TOKEN"]
    owner = repo.split("/")[0].lower()
    limite = int(os.environ.get("LIMITE") or "8")
    locale = (os.environ.get("MOTORE_CATENA") or "").strip().lower() == "locale"
    try:
        righe = linee.carica(call, token) if locale else None
    except linee.Errore as error:
        # Only the log needs them: Liberati of Tecnigrafo reads them to start.
        print(f"the lines of work cannot be read: {error}", file=sys.stderr)
        righe = None
    chiuse = None
    if not tutte and not solo_ammesse:
        pr = call(f"repos/{repo}/pulls/{argv[1]}", token)
        chiuse = {n for n in catena.chiude(pr.get("body") or "")
                  if call(f"repos/{repo}/issues/{n}", token)["state"] == "closed"}
    aperte: list[dict] = []
    for page in range(1, 6):
        batch = call(f"repos/{repo}/issues?state=open&per_page=100&page={page}", token)
        aperte += batch
        if len(batch) < 100:
            break

    letti: dict[int, list[dict]] = {}

    def commenti(n: int) -> list[dict]:
        if n not in letti:
            letti[n] = macchina.semplici(
                call(f"repos/{repo}/issues/{n}/comments?per_page=100", token))
        return letti[n]

    def stato(n: int) -> str | None:
        return macchina.stato(commenti(n), owner)

    def avviata(n: int) -> bool:
        return stato(n) is not None or any(
            c["login"].lower() == owner and STARTED.search(c["body"]) for c in commenti(n))

    corpi = {r["number"]: r.get("body") or "" for r in aperte}

    def pronta(n: int) -> bool:
        return all(call(f"repos/{other}/issues/{m}", token)["state"] == "closed"
                   for other, m in esterne(corpi.get(n, "")))

    posto = None
    if righe is not None:
        etichette = {r["number"]: {lab["name"] for lab in r["labels"]} for r in aperte}

        def posto(n: int) -> int | None:
            return (linee.posto(etichette.get(n, set()), righe, repo.split("/")[1].lower())
                    if righe else None)

    if solo_ammesse:
        si = ammesse([int(n) for n in numeri], avviata, locale)
        no = [n for n in numeri if int(n) not in si]
        if no:
            print("never started, Liberati of Tecnigrafo chooses when (docs/adr/0027): "
                  f"{', '.join('#' + n for n in no)}", file=sys.stderr)
        print("\n".join(str(n) for n in si))
        return 0
    gia = [] if tutte else [int(n) for n in argv[2:]]
    out = scegli(aperte, chiuse, gia, avviata, limite, pronta, posto)
    print(json.dumps(trattieni(out) if locale else out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
