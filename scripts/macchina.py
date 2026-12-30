#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 62575a3de45fd82d7fa7694a0232ae4a4158efcf
#
# What the scripts and the workflows of the chain need to talk to the machine
# of the chain (docs/adr/0027; docs/agenti/catena.md, "Con la macchina della
# catena"), in one place. It matters only when the repository variable
# MOTORE_CATENA is "locale".
#
#     python3 scripts/macchina.py motore
#         # prints github or locale
#     python3 scripts/macchina.py lavoro <issue> <pr|-> <role> <round> <agent> <reason> [options]
#         # sends a job; options is a JSON object
#
# "motore" reads the variable from the environment (the workflows pass it),
# otherwise from the repository. A token that may not read it (the chat of
# Codex could not, #1165, T8) is no reason to stop a chain that runs on
# GitHub: the answer is github, with a warning. If the machine is on, the
# mention written then starts nobody, and the sentinel labels the chain.
#
# "lavoro" sends a repository_dispatch "lavoro" to the private repository of
# the machine, never a mention, and leaves in the issue, or in the pull
# request, a comment with a hidden mark (MANDATO). The machine writes nothing
# there while the job waits for a free runner or for the quota of the agent:
# without the comment scripts/liberati.py would send the job again every hour
# and would not count the chain. With DRY_RUN=1 it only prints the job.
#
# The machine writes every step in a comment with a marker, one line (its
# protocol v1; supervisore/protocollo.py in prova-orchestratore):
#
#     <!-- catena v1: id=… catena=<repo>#<issue> pr=<n|-> ruolo=… giro=<n>
#          agente=… esecutore=… sha=<sha|-> stato=… tentativo=<n> -->
#
# Environment: GITHUB_REPOSITORY; GH_TOKEN_UTENTE or GH_TOKEN (variable,
# comment); MACCHINA_DISPATCH_TOKEN (the job; otherwise the same token, the
# owner's in a terminal); MACCHINA_REPO; GITHUB_API_URL.

from __future__ import annotations

import datetime as dt
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
from dataclasses import dataclass

REPO = "Matleyx78/solid-space"
PRIVATO = "Matleyx78/macchina-catena"
AGENTI = ("claude", "codex")
RUOLI = ("esecuzione", "revisione", "correzioni", "correzioni-ci", "analisi", "ripresa",
         "smistamento")
# The states of a job that is not over.
ATTIVI = ("in-coda", "avviato", "attesa-ci")
MANDATO = "<!-- mandato alla macchina -->"
BOT = "github-actions[bot]"
# The comment of a start is written right after the job is sent: a marker
# this much older than the comment belongs to an earlier job.
SCARTO = 120
PAUSE = (5, 15)
MARKER = re.compile(r"<!-- catena v1: ([^>]*?) -->")
FIELD = re.compile(r"([a-z]+)=(\S+)")


class Errore(RuntimeError):
    """A job that could not be sent, with what to do about it."""


@dataclass(frozen=True)
class Marcatore:
    id: str
    catena: str
    ruolo: str
    giro: int
    agente: str
    stato: str
    pr: int | None = None
    sha: str | None = None
    quando: str = ""          # created_at of its comment


def marcatori(comments: list[dict], owner: str) -> list[Marcatore]:
    """The markers of the comments ({"login", "body", "created_at"}, by time)
    written by the account of the owner, which the machine uses. A marker
    with a missing field is skipped: the machine is the one that checks."""
    out = []
    for c in comments:
        if c["login"].lower() != owner.lower():
            continue
        for body in MARKER.findall(c["body"]):
            f = dict(FIELD.findall(body))
            try:
                out.append(Marcatore(
                    id=f["id"], catena=f["catena"], ruolo=f["ruolo"], giro=int(f["giro"]),
                    agente=f["agente"], stato=f["stato"],
                    pr=None if f.get("pr", "-") == "-" else int(f["pr"]),
                    sha=None if f.get("sha", "-") == "-" else f["sha"],
                    quando=c.get("created_at") or ""))
            except (KeyError, ValueError):
                continue
    return out


def mandati(comments: list[dict], owner: str) -> list[str]:
    """When the jobs were sent: the comments with MANDATO of the owner or of
    a workflow."""
    return [c.get("created_at") or "" for c in comments
            if MANDATO in c["body"] and c["login"].lower() in (owner.lower(), BOT)]


def secondi(quando: str) -> float:
    return dt.datetime.fromisoformat(quando.replace("Z", "+00:00")).timestamp()


def stato(comments: list[dict], owner: str) -> str | None:
    """Where the chain of these comments is: "mandato" (a job sent that has
    not started), the state of its last marker, or None when the machine has
    never been asked."""
    markers = marcatori(comments, owner)
    sent = mandati(comments, owner)
    if not markers:
        return "mandato" if sent else None
    last = markers[-1]
    if sent:
        late = secondi(sent[-1]) - secondi(last.quando)
        if late > (SCARTO if last.stato in ATTIVI else 0):
            return "mandato"
    return last.stato


def semplici(comments: list[dict]) -> list[dict]:
    """The comments of the REST API as the functions above read them."""
    return [{"login": (c.get("user") or {}).get("login") or "", "body": c.get("body") or "",
             "created_at": c.get("created_at") or ""} for c in comments]


def call(method: str, path: str, token: str, body=None):
    api = os.environ.get("GITHUB_API_URL") or "https://api.github.com"
    req = urllib.request.Request(
        f"{api}{path}", method=method,
        data=json.dumps(body).encode() if body is not None else None,
        headers={"Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read() or "null")


def pages(path: str, token: str) -> list[dict]:
    out: list[dict] = []
    for page in range(1, 21):
        sep = "&" if "?" in path else "?"
        batch = call("GET", f"{path}{sep}per_page=100&page={page}", token)
        out += batch
        if len(batch) < 100:
            break
    return out


def motore(repo: str, token: str) -> str:
    """github or locale (see the top of the file)."""
    value = os.environ.get("MOTORE_CATENA") or ""
    if not value:
        try:
            value = call("GET", f"/repos/{repo}/actions/variables/MOTORE_CATENA", token)["value"]
        except urllib.error.HTTPError as exc:
            if exc.code == 404:
                print("MOTORE_CATENA is not set: github", file=sys.stderr)
            else:
                print(f"WARNING: MOTORE_CATENA not read (HTTP {exc.code}), taken as github: the "
                      "hand-over is a mention. If the machine of the chain is on, it starts "
                      "nobody: run the command again with MOTORE_CATENA=locale.", file=sys.stderr)
            return "github"
        except OSError as exc:
            print(f"WARNING: MOTORE_CATENA not read ({exc}), taken as github.", file=sys.stderr)
            return "github"
    # As in the conditions of the workflows, where case does not count.
    return "locale" if value.strip().lower() == "locale" else "github"


def manda(tipo: str, payload: dict, token: str) -> None:
    """Sends an event ("lavoro" or "ci-finita") to the machine. A failure of
    the network or of GitHub is tried again: an event that arrives twice does
    not start a job twice."""
    target = os.environ.get("MACCHINA_REPO") or PRIVATO
    if not token:
        raise Errore("no token to send the event: is the secret MACCHINA_DISPATCH_TOKEN missing?")
    for pausa in (*PAUSE, None):
        try:
            call("POST", f"/repos/{target}/dispatches", token,
                 {"event_type": tipo, "client_payload": payload})
            return
        except urllib.error.HTTPError as exc:
            if exc.code < 500:
                raise Errore(f"the machine did not get the event (HTTP {exc.code}): is the token "
                             "MACCHINA_DISPATCH_TOKEN expired, or without access to MACCHINA_REPO?"
                             ) from exc
            why = f"HTTP {exc.code}"
        except OSError as exc:
            why = str(exc)
        if pausa is None:
            raise Errore(f"the machine did not get the event ({why}): run it again")
        time.sleep(pausa)


def lavoro(repo: str, issue: int, pr: int | None, ruolo: str, giro: int, agente: str,
           motivo: str, opzioni: dict | None = None, sha: str | None = None) -> dict:
    """The payload of a job."""
    if ruolo not in RUOLI:
        raise Errore(f"unknown role: {ruolo}")
    if agente not in AGENTI:
        raise Errore(f"unknown agent: {agente}")
    return {"repo": repo, "issue": issue, "pr": pr, "ruolo": ruolo, "giro": giro,
            "agente": agente, "sha": sha, "motivo": " ".join(motivo.split())[:300],
            "opzioni": opzioni or {}}


def descrizione(ev: dict) -> str:
    """The job in words. Never a mention, nor the words that begin a report."""
    giro = f" (giro {ev['giro']})" if ev["giro"] else ""
    return f"{ev['ruolo']}{giro} a {ev['agente'].capitalize()}"


def testo_mandato(ev: dict) -> str:
    # In a comment of the owner a mention starts an agent when MOTORE_CATENA
    # goes back to github: none may come in with the reason.
    motivo = ev["motivo"].replace("@", "")
    return (f"**Mandato alla macchina**: {descrizione(ev)}." + (f" {motivo}" if motivo else "")
            + "\n\nParte appena c'è posto; se la quota dell'agente è finita, quando torna."
            + f"\n\n{MANDATO}")


def main(argv: list[str]) -> int:
    repo = os.environ.get("GITHUB_REPOSITORY") or REPO
    token = os.environ.get("GH_TOKEN_UTENTE") or os.environ.get("GH_TOKEN") or ""
    if argv[1:] == ["motore"]:
        print(motore(repo, token))
        return 0
    if (len(argv) not in (8, 9) or argv[1] != "lavoro" or not argv[2].isdigit()
            or not (argv[3] == "-" or argv[3].isdigit()) or not argv[5].isdigit()):
        print(f"usage: {argv[0]} motore | lavoro <issue> <pr|-> <role> <round> <agent> <reason> "
              "[options]", file=sys.stderr)
        return 2
    issue, pr = int(argv[2]), None if argv[3] == "-" else int(argv[3])
    try:
        ev = lavoro(repo, issue, pr, argv[4], int(argv[5]), argv[6], argv[7],
                    json.loads(argv[8]) if len(argv) == 9 else {})
        if os.environ.get("DRY_RUN") == "1":
            print("would send: " + json.dumps(ev, ensure_ascii=False))
            return 0
        manda("lavoro", ev, os.environ.get("MACCHINA_DISPATCH_TOKEN") or token)
    except (Errore, json.JSONDecodeError) as exc:
        print(f"#{issue}: {exc}", file=sys.stderr)
        return 1
    print(f"#{issue}: sent to the machine: {descrizione(ev)}")
    try:
        call("POST", f"/repos/{repo}/issues/{pr or issue}/comments", token,
             {"body": testo_mandato(ev)})
    except OSError as exc:
        # The job is on its way: only the comment is missing.
        print(f"WARNING: #{pr or issue}: comment not written ({exc})", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
