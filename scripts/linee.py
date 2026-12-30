#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 62575a3de45fd82d7fa7694a0232ae4a4158efcf
#
# The lines of work, L1 to L6 (docs/LAVORO-IN-PARALLELO.md, "Le linee";
# docs/adr/0027). The owner keeps them in one issue of
# Tecnigrafo, open and with the label `linee`, for the two repositories: one
# checkbox for each line, on when ticked, and the order is the precedence.
#
#     - [x] L1 · tecnigrafo · DWG (0.8.3, 0.8.4)
#     - [ ] L4 · solid-space · base 3D (0.6)
#     - [ ] L6 · libera
#
# It is an issue, not a file of the machine, because scripts/liberati.py runs
# in the runners of GitHub and the owner must be able to change it from the
# phone.
#
# An issue of a stage is on a line with the label of the line. Without one it
# is after every line, and always on: nothing stops in silence because a label
# is missing. An issue whose lines are all off, or of another repository, or
# not in the list, is not started. A list that cannot be read is an error, not
# an empty list: nothing starts until it is right.
#
#     python3 scripts/linee.py
#         # prints the lines, to check the issue
#
# Environment: GH_TOKEN (or GITHUB_TOKEN), GITHUB_REPOSITORY.

from __future__ import annotations

import json
import os
import re
import sys
import urllib.request
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import catena  # noqa: E402

API = "https://api.github.com"
CASA = "Matleyx78/tecnigrafo"
ETICHETTA = "linee"
NOMI = ("L1", "L2", "L3", "L4", "L5", "L6")
LIBERA = "libera"
REPOSITORY = ("tecnigrafo", "solid-space", LIBERA)
CASELLA = re.compile(r"^\s*[-*+]\s+\[(.)\]\s*(.*)$")
RIGA = re.compile(r"^\**(L\d+)\**\s*[·|:–—-]?\s*([A-Za-z][A-Za-z0-9_-]*)(?![A-Za-z0-9_-])")


class Errore(RuntimeError):
    """The issue of the lines cannot be read."""


@dataclass(frozen=True)
class Linea:
    nome: str
    accesa: bool
    repo: str           # tecnigrafo, solid-space or libera


def leggi(body: str) -> list[Linea]:
    """The lines of the issue, in order of precedence. Every checkbox is a
    line: one that cannot be read is an error."""
    out: list[Linea] = []
    for text in catena.fuori_dal_codice(body or "").splitlines():
        box = CASELLA.match(text)
        if not box:
            continue
        row = RIGA.match(box.group(2).strip())
        if not row or box.group(1) not in " xX":
            raise Errore(f"line not understood: {text.strip()!r}")
        nome, repo = row.group(1), row.group(2).lower()
        if nome not in NOMI:
            raise Errore(f"{nome}: the lines are {NOMI[0]} to {NOMI[-1]}")
        if repo not in REPOSITORY:
            raise Errore(f"{nome}: {repo!r} is not one of {', '.join(REPOSITORY)}")
        if nome in {linea.nome for linea in out}:
            raise Errore(f"{nome} is there twice")
        out.append(Linea(nome, box.group(1) != " ", repo))
    if not out:
        raise Errore("no line in the issue")
    return out


def posto(labels: set[str], linee: list[Linea], repo: str) -> int | None:
    """The precedence of an issue of `repo` (short name) with these labels, 0
    first; None when its lines are off. Without a label of a line: after all
    of them."""
    sue = labels & set(NOMI)
    if not sue:
        return len(linee)
    accese = [i for i, linea in enumerate(linee)
              if linea.nome in sue and linea.accesa and linea.repo == repo]
    return min(accese) if accese else None


def scegli_issue(issues: list[dict], owner: str) -> dict | None:
    """The issue of the lines among the open ones with the label, or None. Only
    one of the owner counts."""
    sue = [r for r in issues if "pull_request" not in r
           and ((r.get("user") or {}).get("login") or "").lower() == owner.lower()]
    if len(sue) > 1:
        raise Errore("more than one open issue with the label " + ETICHETTA + ": "
                     + ", ".join(f"#{r['number']}" for r in sue))
    return sue[0] if sue else None


def carica(call, token: str) -> list[Linea] | None:
    """The lines from GitHub, or None when there is no issue: then every issue
    starts by its number, as without lines. `call(path, token)` reads the REST
    API."""
    issue = scegli_issue(
        call(f"repos/{CASA}/issues?labels={ETICHETTA}&state=open&per_page=100", token),
        CASA.split("/")[0])
    if issue is None:
        return None
    try:
        return leggi(issue.get("body") or "")
    except Errore as error:
        raise Errore(f"{CASA}#{issue['number']}: {error}") from None


def call(path: str, token: str):
    req = urllib.request.Request(f"{API}/{path}", headers={
        "Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req) as resp:
        return json.loads(resp.read() or "null")


def main() -> int:
    token = os.environ.get("GH_TOKEN") or os.environ["GITHUB_TOKEN"]
    try:
        linee = carica(call, token)
    except Errore as error:
        print(error, file=sys.stderr)
        return 1
    if linee is None:
        print(f"no open issue with the label {ETICHETTA} in {CASA}: no lines")
        return 0
    for linea in linee:
        print(f"{linea.nome} {'on' if linea.accesa else 'off':3} {linea.repo}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
