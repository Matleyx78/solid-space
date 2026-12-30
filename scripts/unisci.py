#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 349fb4adff2b9be5c74c066cb6cc524421eb8886
#
# The merge command of the owner (the common guide, docs/GUIDA-RESPONSABILE.md
# of Tecnigrafo, A3; docs/DECISIONI.md, 2026-12-05), run by
# .github/workflows/unisci.yml when the owner puts the label AAA-UNISCI on a
# pull request. In order:
#
# 1. the review, as the rules ask: every pull request has `pronta`; a package
#    (`[X.Y-PSN]` in the title of the pull request or of its issue, or the
#    label `pacchetto` on its issue) also a report «Revisione di <agent>» of
#    the agent that is not the one of its issue; a correction of the contract
#    ("Revisione del contratto: da fare", or `[X.Y-CS]` in its title) the «Verbale della revisione del
#    contratto» (docs/CONTRATTI.md, «Le correzioni del contratto»);
# 2. every check of the last commit green, no `decisione` on the pull request
#    nor on the issues it closes (Tecnigrafo#1143, point 4), the issue
#    «main rosso» closed, or cited in the description
#    of the pull request (the correction of main: then the branch is always
#    updated with main first, and its green CI is the proof). Checks still
#    running are awaited; jobs cancelled because GitHub found no machine
#    («not acquired», macOS) are run again, or the branch is updated with
#    main at once when it is behind (Tecnigrafo#1143, macOS, point 2);
# 3. if main has changed since the branch left it with files other than
#    documents (*.md), the branch is updated with main (merge commit), and
#    every check of the new commit is awaited (ci.yml first, then the other
#    workflows), then step 2 again;
# 4. squash and merge, with the owner's Signed-off-by line, as the owner (the
#    RELAY_PAT secret), so that "Dopo il merge" starts.
#
# When a step fails it answers in the pull request why, and merges nothing.
# Either way the label AAA-UNISCI is taken away at the end, so that putting it
# back tries again. A pull request without the label any more was already
# done by the queue: it is left alone, without a comment.
#
# The queue (Tecnigrafo#1159): GitHub keeps one waiting run per concurrency
# group and cancels the older one, which then leaves its label and says nothing. So at
# the end of every run the script takes, one at a time and in the order the
# owner put the label, the open pull requests that still have AAA-UNISCI; the
# hourly run (--coda) takes the ones left by a run that stopped.
#
# The automatic merge (docs/DECISIONI.md, 2026-12-12; Tecnigrafo#1197,
# pista 1b): the hourly run also takes, after the queue, every open pull
# request with `pronta` and without AAA-UNISCI, `decisione`, `ferma` or
# `avvia-da-chat`, whose checks are green, and goes through the same steps.
# Until it reaches the merge it is silent: a pull request not ready yet is
# tried again the next hour. The owner reads after the merge; `ferma` keeps a
# pull request out.
#
# At once, without the hourly run (docs/adr/0027), with the machine of the
# chain (MOTORE_CATENA=locale, in the condition of unisci.yml): GitHub starts
# the hourly run every four to ten hours, so the label `pronta` runs
# the automatic merge on its pull request (--pronta), which waits for the
# checks still running; then the queue and the other pull requests of the
# automatic merge, as the hourly run does, because GitHub cancels the older
# waiting run.
#
# A conflict with main (same decision), with the machine of the chain
# (MOTORE_CATENA=locale): GitHub refuses the update of the branch, and nobody
# would know in the automatic merge. The pull request goes back to the
# executor of its issue: a job "ripresa" sent to the machine, which merges
# main into the branch and solves the conflicts; `pronta` is taken away, and
# comes back after the CI and the review of the new commit. After CONFLITTI
# times on one pull request the owner decides: `decisione`, with the line to
# copy. Without the machine nothing changes: a comment with AAA-UNISCI,
# silence in the automatic merge.
#
# The conflict is not left to wait for `pronta` (Tecnigrafo, 29/12/2026: #1336 was in
# conflict from the merge of #1329, and went back to its executor 71 minutes
# later, after its CI and behind the run that was waiting for the CI of
# #1341). At the start of every run, and after every pull request it has gone
# through, the script looks at every open pull request: one in conflict with
# main, of a chain, without `decisione`, `ferma` or `avvia-da-chat`, that is
# only waiting for its CI or for the merge, goes back to its executor at once.
# Since a pull request may then get `pronta` from the CI of the commit before
# the solution, the automatic merge takes a pull request the machine has
# worked on only when the last word of the machine on it is `pronta`.
#
#     python3 scripts/unisci.py <pr>          # that pull request, then the queue
#     python3 scripts/unisci.py --coda        # the queue, then the automatic merge
#     python3 scripts/unisci.py --pronta <pr> # the automatic merge of that pull
#                                             # request at once, then as --coda
#     python3 scripts/unisci.py --controlli <pr>
#         # exit 0 when every check of the last commit is finished and green
#         # (scripts/passa.sh, before a review), 4 otherwise, with the list
#
# Environment: GH_TOKEN (the RELAY_PAT secret), GITHUB_REPOSITORY, DRY_RUN=1
# to only print; for a conflict MOTORE_CATENA, MACCHINA_DISPATCH_TOKEN and
# MACCHINA_REPO (scripts/macchina.py).

from __future__ import annotations

import json
import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import catena  # noqa: E402
import macchina  # noqa: E402

API = "https://api.github.com"
SIGNED_OFF = "Signed-off-by: Matleyx78 <18114626+Matleyx78@users.noreply.github.com>"
PACKAGE_TITLE = re.compile(r"\[\d+\.\d+(?:\.\d+)?-PS?\d+[a-z]?\]")
CORRECTION = "Revisione del contratto: da fare"
# The pull request of a review of the contract, [X.Y-CS], always changes it.
CONTRACT_TITLE = re.compile(r"\[\d+\.\d+(?:\.\d+)?-CS?\]")
REPORT = re.compile(r"^\s*\**Revisione di (Claude|Codex)\b", re.IGNORECASE | re.MULTILINE)
CORRECTION_REPORT = re.compile(r"^\s*\**Verbale della revisione del contratto", re.MULTILINE)
GREEN = {"success", "skipped", "neutral"}
LABEL = "AAA-UNISCI"
# Labels that keep a pull request out of the automatic merge.
NOT_AUTO = {LABEL, "decisione", "ferma", "avvia-da-chat"}
# The annotation of a job that GitHub cancelled without a machine for it.
NOT_ACQUIRED = "not acquired"
# How many times a run is started again for jobs without a machine.
RERUNS = 2
# The check of this very workflow (job "unisci" of unisci.yml) is on the head of
# the pull request too: in progress while it runs, red after a refusal. It is
# not a check of the pull request.
OWN_CHECKS = {"unisci"}
# How long the other workflows may still run after ci.yml, after an update
# with main (seconds), and how often to look.
ALL_CHECKS_MAX = 90 * 60
ALL_CHECKS_PAUSE = 60
# How many times a pull request in conflict with main goes back to its
# executor by itself, and the mark of the comment that counts them.
CONFLITTI = 3
CONFLITTO = "<!-- unisci: conflitto con main -->"
# The commit a conflict was sent for, in its comment: the same commit is not
# sent again before this many seconds (the job may be waiting for a runner).
TESTA = "<!-- unisci: testa {sha} -->"
CONFLITTO_RIPETI = 60 * 60
# The states of the machine in which an agent is at work on the pull request,
# or about to (scripts/macchina.py). In `attesa-ci` only a CI is running.
AL_LAVORO = ("in-coda", "avviato", "mandato")
# Labels that keep a pull request in conflict away from its executor.
NON_RISOLVERE = {"decisione", "ferma", "avvia-da-chat"}
# What the executor is asked (scripts/macchina.py keeps 300 characters).
RISOLVI = ("Nessuna decisione nuova: la pull request #{pr} è in conflitto con main. Unisci "
           "origin/main nel ramo (merge, non rebase), risolvi i conflitti tenendo le modifiche di "
           "entrambe le parti, pre-verifica e push. Non cambiare altro; nel commento scrivi i file "
           "in conflitto.")


def manca_revisione(pr: dict, labels: set[str], comments: list[str],
                    executor: str | None, package: bool = False) -> str | None:
    """Why the review is missing, or None when it is there. package: the
    issue of the pull request is a package (the title of a pull request
    does not always carry `[X.Y-PSN]`, as in #449, "(PS8)")."""
    if "pronta" not in labels:
        return "manca l'etichetta `pronta`"
    body = pr.get("body") or ""
    if (CORRECTION in body or CONTRACT_TITLE.search(pr.get("title") or "")) and not any(CORRECTION_REPORT.search(c) for c in comments):
        return "manca il «Verbale della revisione del contratto»"
    if package or PACKAGE_TITLE.search(pr.get("title") or ""):
        reviewers = [m.group(1).lower() for c in comments for m in [REPORT.search(c)] if m]
        if not reviewers:
            return "manca il verbale «Revisione di <agente>»"
        if executor and reviewers[-1] == executor:
            return f"l'ultimo verbale è di {executor}, che è l'esecutore: serve quello dell'altro agente"
    return None


def ultimi(check_runs: list[dict]) -> list[dict]:
    """The newest run of every check: a check run again on the same commit
    (a workflow started twice, the older one cancelled) counts only once."""
    newest: dict[str, dict] = {}
    for r in check_runs:
        if r["name"] in OWN_CHECKS:
            continue
        if r["name"] not in newest or r["id"] > newest[r["name"]]["id"]:
            newest[r["name"]] = r
    return list(newest.values())


def controlli_rossi(check_runs: list[dict]) -> list[str]:
    """The checks of the last commit that are not finished and green."""
    return [f"{r['name']} ({r.get('conclusion') or r['status']})" for r in ultimi(check_runs)
            if r["status"] != "completed" or r.get("conclusion") not in GREEN]


def in_corso(check_runs: list[dict]) -> list[str]:
    """The checks of the last commit that have not finished yet."""
    return [r["name"] for r in ultimi(check_runs) if r["status"] != "completed"]


def falliti(check_runs: list[dict]) -> list[dict]:
    """The newest runs of the checks that finished and are not green."""
    return [r for r in ultimi(check_runs)
            if r["status"] == "completed" and r.get("conclusion") not in GREEN]


def stato_ci(check_runs: list[dict], non_assegnato) -> str:
    """The state of the checks of the last commit: "verde", "in_corso",
    "non_assegnati" (the only failures are jobs cancelled without a machine:
    `non_assegnato(run)` says it from the annotations) or "rossi". Without
    any check passed yet the CI has not really started: "in_corso"."""
    failed = falliti(check_runs)
    if failed:
        if all(r.get("conclusion") == "cancelled" and non_assegnato(r) for r in failed):
            return "non_assegnati"
        return "rossi"
    if in_corso(check_runs) or not any(r.get("conclusion") == "success"
                                         for r in ultimi(check_runs)):
        return "in_corso"
    return "verde"


def run_id(check_run: dict) -> int | None:
    """The workflow run of a check run, from its link (…/actions/runs/<id>/job/…)."""
    m = re.search(r"/actions/runs/(\d+)", check_run.get("details_url") or "")
    return int(m.group(1)) if m else None


def automatici(pulls: list[dict]) -> list[int]:
    """The open pull requests for the automatic merge, oldest first: `pronta`,
    not a draft, none of the labels of NOT_AUTO."""
    out = []
    for p in pulls:
        labels = {lab["name"] for lab in p.get("labels", [])}
        if "pronta" in labels and not labels & NOT_AUTO and not p.get("draft"):
            out.append(p["number"])
    return sorted(out)


def cita(body: str, issue: int) -> bool:
    """True when the description of a pull request cites the issue (#N or its
    link): the pull request says it corrects «main rosso»."""
    return re.search(rf"(?<![\w/&])#{issue}\b|/issues/{issue}\b", body or "") is not None


def prima_in_coda(candidates: list[tuple[int, str | None, str | None]], owner: str,
                  done: set[int]) -> int | None:
    """The next pull request of the queue: candidates are (number, when the
    label was last put, by whom). Only the owner's labels count; the oldest
    first, a number never twice in one run."""
    ok = [(when, n) for n, when, who in candidates
          if n not in done and when and (who or "").lower() == owner.lower()]
    return min(ok)[1] if ok else None


def tocca_codice(files: list[str]) -> bool:
    """True when the files changed on main since the branch left it are not all
    documents: then the branch must be tried again with them."""
    return any(not f.endswith(".md") for f in files)


def messaggio(commits: list[str]) -> str:
    """The squash message: the messages of the commits, then the owner's
    Signed-off-by, once."""
    parts = [c.strip() for c in commits if c.strip()]
    text = "\n\n".join(f"* {p}" for p in parts) if len(parts) > 1 else (parts[0] if parts else "")
    lines = [line for line in text.splitlines() if line.strip() != SIGNED_OFF]
    return "\n".join(lines).rstrip() + "\n\n" + SIGNED_OFF


class GitHub:
    def __init__(self, repo: str, token: str) -> None:
        self.repo, self.token = repo, token

    def call(self, method: str, path: str, body=None):
        req = urllib.request.Request(
            f"{API}/repos/{self.repo}{path}", method=method,
            data=json.dumps(body).encode() if body is not None else None,
            headers={"Authorization": f"Bearer {self.token}",
                     "Accept": "application/vnd.github+json"})
        with urllib.request.urlopen(req) as resp:
            return json.loads(resp.read() or "null")

    def grezzi(self, number: int) -> list[dict]:
        """The comments as the API gives them, oldest first."""
        out: list[dict] = []
        for page in range(1, 6):
            batch = self.call("GET", f"/issues/{number}/comments?per_page=100&page={page}")
            out += batch
            if len(batch) < 100:
                break
        return out

    def comments(self, number: int) -> list[str]:
        return [c.get("body") or "" for c in self.grezzi(number)]

    def check_runs(self, sha: str) -> list[dict]:
        return self.call("GET", f"/commits/{sha}/check-runs?per_page=100").get("check_runs", [])

    def issue(self, body: str) -> tuple[str | None, bool]:
        """The agent of the first linked issue, and whether it is a package."""
        linked = catena.collegate(body)
        if not linked:
            return None, False
        issue = self.call("GET", f"/issues/{linked[0]}")
        labels = [lab["name"] for lab in issue["labels"]]
        agents = [lab.split(":", 1)[1] for lab in labels if lab.startswith("agente:")]
        package = "pacchetto" in labels or bool(PACKAGE_TITLE.search(issue.get("title") or ""))
        return (agents[0] if agents else None), package

    def queue(self) -> list[tuple[int, str | None, str | None]]:
        """The open pull requests with the label, with when and by whom it was
        last put (from the events of the issue)."""
        items = self.call("GET", f"/issues?state=open&labels={LABEL}&per_page=100")
        out = []
        for item in items:
            if "pull_request" not in item:
                continue
            when = who = None
            for page in range(1, 11):
                batch = self.call("GET", f"/issues/{item['number']}/events?per_page=100&page={page}")
                for e in batch:
                    if e.get("event") == "labeled" and (e.get("label") or {}).get("name") == LABEL:
                        when, who = e["created_at"], (e.get("actor") or {}).get("login")
                if len(batch) < 100:
                    break
            out.append((item["number"], when, who))
        return out

    def non_assegnato(self, check_run: dict) -> bool:
        """True when GitHub cancelled the job without a machine for it."""
        notes = self.call("GET", f"/check-runs/{check_run['id']}/annotations?per_page=50")
        return any(NOT_ACQUIRED in (n.get("message") or "") for n in notes or [])

    def rilancia(self, check_runs: list[dict]) -> None:
        """Runs again the failed jobs of the workflow runs of these checks."""
        for rid in sorted({run_id(r) for r in check_runs} - {None}):
            self.call("POST", f"/actions/runs/{rid}/rerun-failed-jobs")

    def decisioni(self, body: str) -> list[int]:
        """The issues the pull request closes that carry `decisione`."""
        out = []
        for n in catena.chiude(body):
            labels = {lab["name"] for lab in self.call("GET", f"/issues/{n}")["labels"]}
            if "decisione" in labels:
                out.append(n)
        return out

    def main_rosso(self) -> int | None:
        issues = self.call("GET", "/issues?state=open&per_page=100")
        return next((i["number"] for i in issues
                     if "pull_request" not in i and i["title"] == "main rosso"), None)


def answer(gh: GitHub, number: int, text: str, dry_run: bool, auto: bool = False,
           loud: bool = False) -> int:
    """Says why a pull request is not merged. In the automatic merge only
    after an update with main (`loud`): before that the pull request is just
    tried again the next hour."""
    print(f"#{number}: {text}")
    if dry_run or (auto and not loud):
        return 1
    if auto:
        body = (f"**Merge automatico** non eseguito: {text} Il merge automatico riprova "
                f"ogni ora; per unire subito, quando è tutto verde, metti `{LABEL}`.")
    else:
        body = f"**{LABEL}** non eseguito: {text} Togli e rimetti l'etichetta per riprovare."
    gh.call("POST", f"/issues/{number}/comments", {"body": body})
    return 1


def wait_ci(gh: GitHub, number: int) -> int:
    """scripts/ci-attendi.sh on the pull request, resumed while it says 3;
    then every other check of the new commit, until it has finished
    (Tecnigrafo#1138: another workflow was still running)."""
    script = Path(__file__).resolve().parent / "ci-attendi.sh"
    for _ in range(12):
        done = subprocess.run(["bash", str(script), str(number)])
        if done.returncode != 3:
            break
    if done.returncode != 0:
        return done.returncode
    waited = 0
    while True:
        sha = gh.call("GET", f"/pulls/{number}")["head"]["sha"]
        running = in_corso(gh.check_runs(sha))
        if not running:
            return 0
        if waited >= ALL_CHECKS_MAX:
            print("still running: " + ", ".join(running))
            return 3
        print(f"waiting for: {', '.join(running)}")
        time.sleep(ALL_CHECKS_PAUSE)
        waited += ALL_CHECKS_PAUSE


def attendi(gh: GitHub, number: int) -> None:
    """Waits until no check of the last commit is running, for at most
    ALL_CHECKS_MAX seconds."""
    waited = 0
    while waited < ALL_CHECKS_MAX:
        sha = gh.call("GET", f"/pulls/{number}")["head"]["sha"]
        if stato_ci(gh.check_runs(sha), gh.non_assegnato) != "in_corso":
            return
        time.sleep(ALL_CHECKS_PAUSE)
        waited += ALL_CHECKS_PAUSE


def ci_pronta(gh: GitHub, number: int, dry_run: bool, auto: bool) -> bool:
    """Brings the checks of the last commit to an end before step 2: waits
    for the running ones (not in the hourly automatic merge, auto, which
    tries again the next hour) and runs again, at most RERUNS times, the jobs that found no
    machine; when the pull request is behind main it updates it at once
    instead, since the update runs the whole CI again (Tecnigrafo#1143, macOS). True
    when step 2 can look at the checks."""
    for _ in range(RERUNS + 1):
        pr = gh.call("GET", f"/pulls/{number}")
        runs = gh.check_runs(pr["head"]["sha"])
        state = stato_ci(runs, gh.non_assegnato)
        if state == "in_corso":
            if auto:
                print(f"#{number}: checks still running")
                return False
            if not dry_run:
                attendi(gh, number)
            continue
        if state != "non_assegnati":
            return True
        print(f"#{number}: jobs without a machine")
        if dry_run:
            return True
        compare = gh.call("GET", f"/compare/{pr['head']['sha']}...{pr['base']['ref']}")
        if compare.get("ahead_by", 0):
            gh.call("PUT", f"/pulls/{number}/update-branch", {"expected_head_sha": pr["head"]["sha"]})
            time.sleep(30)
            wait_ci(gh, number)
        else:
            gh.rilancia([r for r in falliti(runs)])
            time.sleep(30)
            attendi(gh, number)
    return True


def checks_ok(gh: GitHub, number: int, dry_run: bool,
              auto: bool = False, loud: bool = False) -> tuple[dict | None, int, bool]:
    """The pull request when it can go on, the exit status, and whether it is
    the correction of an open «main rosso» (then it is always updated with
    main before the merge)."""
    pr = gh.call("GET", f"/pulls/{number}")
    labels = {lab["name"] for lab in pr["labels"]}
    if "decisione" in labels:
        return None, answer(gh, number, "la pull request ha `decisione`.", dry_run, auto, loud), False
    waiting = gh.decisioni(pr.get("body") or "")
    if waiting:
        issues = ", ".join(f"#{n}" for n in waiting)
        return None, answer(gh, number, f"la issue che chiude ({issues}) ha `decisione`.",
                            dry_run, auto, loud), False
    red = controlli_rossi(gh.check_runs(pr["head"]["sha"]))
    if red:
        return None, answer(gh, number, "controlli non verdi: " + ", ".join(red) + ".",
                            dry_run, auto, loud), False
    open_red = gh.main_rosso()
    if open_red and not cita(pr.get("body") or "", open_red):
        return None, answer(gh, number, f"la issue «main rosso» (#{open_red}) è aperta; se questa "
                            f"pull request corregge `main`, citala (#{open_red}) nella descrizione.",
                            dry_run, auto, loud), False
    return pr, 0, bool(open_red)


def unisci(gh: GitHub, number: int, dry_run: bool, auto: bool = False,
           aspetta: bool = False) -> int:
    """One pull request: with AAA-UNISCI (auto False) or in the automatic
    merge (auto True, silent until the update with main). aspetta: the
    automatic merge waits for the checks still running (--pronta)."""
    pr = gh.call("GET", f"/pulls/{number}")
    labels = {lab["name"] for lab in pr["labels"]}
    if auto and (labels & NOT_AUTO or "pronta" not in labels):
        print(f"#{number}: not for the automatic merge any more")
        return 0
    if not auto and LABEL not in labels:
        print(f"#{number}: no {LABEL} any more (already done by the queue)")
        return 0
    if pr["state"] != "open":
        return answer(gh, number, "la pull request non è aperta.", dry_run, auto)
    if auto and parola_della_macchina(gh.grezzi(number), gh.repo.split("/")[0]) not in (None, "pronta"):
        print(f"#{number}: `pronta`, but it is not the last word of the machine: not merged")
        return 0
    executor, package = gh.issue(pr.get("body") or "")
    why = manca_revisione(pr, labels, gh.comments(number), executor, package)
    if why:
        return answer(gh, number, why + ".", dry_run, auto)
    if not ci_pronta(gh, number, dry_run, auto and not aspetta):
        return 1
    pr, status, fixes_main = checks_ok(gh, number, dry_run, auto)
    if pr is None:
        return status
    compare = gh.call("GET", f"/compare/{pr['head']['sha']}...{pr['base']['ref']}")
    behind = compare.get("ahead_by", 0)
    if behind and (fixes_main or tocca_codice([f["filename"] for f in compare.get("files", [])])):
        print(f"main has {behind} new commits: updating the branch")
        if dry_run:
            return 0
        gh.call("PUT", f"/pulls/{number}/update-branch",
                {"expected_head_sha": pr["head"]["sha"]})
        time.sleep(30)
        if wait_ci(gh, number) != 0:
            ci_pronta(gh, number, dry_run, False)
        pr, status, fixes_main = checks_ok(gh, number, dry_run, auto, loud=True)
        if pr is None:
            return status
    commits = [c["commit"]["message"] for c in gh.call("GET", f"/pulls/{number}/commits?per_page=100")]
    body = {"merge_method": "squash", "sha": pr["head"]["sha"],
            "commit_title": f"{pr['title']} (#{number})", "commit_message": messaggio(commits)}
    if dry_run:
        print(json.dumps(body, indent=2))
        return 0
    try:
        gh.call("PUT", f"/pulls/{number}/merge", body)
    except urllib.error.HTTPError as error:
        if conflitto(gh, number, dry_run):
            return 1
        return answer(gh, number, f"GitHub ha rifiutato il merge ({error.code}).", dry_run, auto,
                      loud=True)
    print(f"#{number} merged")
    return 0


def perche(gh: GitHub, number: int, error: Exception) -> str:
    """What to say in the pull request when a call of the API stopped the
    merge. A conflict with main is the case the owner can act on: GitHub
    refuses the update of the branch with 422."""
    try:
        if gh.call("GET", f"/pulls/{number}").get("mergeable") is False:
            return ("il ramo è in conflitto con `main`: va aggiornato e i conflitti vanno "
                    "risolti prima di unire.")
    except (urllib.error.URLError, ValueError):
        pass
    return f"errore di GitHub ({error}): i particolari sono nel log del workflow *Unisci*."


def parola_della_macchina(raw: list[dict], owner: str) -> str | None:
    """What the machine of the chain said last on a pull request, from its
    comments: None when it never worked on it, "pronta" when its last marker
    closes a job and gives `pronta` in its first line, "altro" otherwise (an
    agent at work, a CI awaited, corrections asked...). A `pronta` put before
    that last word covers commits or findings nobody has cleared."""
    comments = macchina.semplici(raw)
    if not macchina.marcatori(comments, owner):
        return None
    if macchina.stato(comments, owner) != "concluso":
        return "altro"
    last = [c["body"] for c in comments
            if c["login"].lower() == owner.lower() and macchina.MARKER.search(c["body"])][-1]
    return "pronta" if "`pronta`" in last.strip().splitlines()[0] else "altro"


def conflitto(gh: GitHub, number: int, dry_run: bool, passata: bool = False) -> bool:
    """A pull request that GitHub cannot update or merge because it is in
    conflict with main, when the machine of the chain is on: sends it back to
    the executor of its issue (see the top of the file). True when the
    conflict is in the hands of the machine or of the owner, and there is
    nothing more to say; False when it is not this case. passata: called for
    every open pull request, not for one that is being merged; then the ones
    waiting for the owner are left alone."""
    if (os.environ.get("MOTORE_CATENA") or "").strip().lower() != "locale":
        return False
    pr = gh.call("GET", f"/pulls/{number}")
    for _ in range(3):
        if pr.get("mergeable") is not None:
            break
        time.sleep(10)  # GitHub is still working it out
        pr = gh.call("GET", f"/pulls/{number}")
    if pr.get("mergeable") is not False or pr.get("state") != "open":
        return False
    linked = catena.collegate(pr.get("body") or "")
    executor, _ = gh.issue(pr.get("body") or "")
    if not linked or executor not in macchina.AGENTI:
        return False
    labels = {lab["name"] for lab in pr["labels"]}
    if passata:
        if pr.get("draft") or labels & NON_RISOLVERE:
            return False
        issue = gh.call("GET", f"/issues/{linked[0]}")
        if {lab["name"] for lab in issue.get("labels", [])} & NON_RISOLVERE:
            return False
    owner = gh.repo.split("/")[0]
    raw = gh.grezzi(number)
    ours = [c for c in raw if CONFLITTO in (c.get("body") or "")
            and ((c.get("user") or {}).get("login") or "").lower() == owner.lower()]
    head = TESTA.format(sha=pr["head"]["sha"])
    just_sent = any(head in c["body"] and c.get("created_at")
                    and time.time() - macchina.secondi(c["created_at"]) < CONFLITTO_RIPETI for c in ours)
    state = macchina.stato(macchina.semplici(raw), owner)
    if just_sent or state in AL_LAVORO:
        print(f"#{number}: in conflict with main, the machine is already at work on it")
        # A `pronta` from the CI of this commit, which no longer counts.
        if "pronta" in labels and not dry_run:
            gh.call("DELETE", f"/issues/{number}/labels/pronta")
        return True
    if passata and state != "attesa-ci" and parola_della_macchina(raw, owner) != "pronta":
        # Between two jobs of the machine (corrections asked and not started
        # yet, a job interrupted): the next round finds it when it is still.
        return False
    sent = len(ours)
    if sent >= CONFLITTI:
        text = (f"**Conflitto con `main`** di nuovo, dopo {CONFLITTI} riprese automatiche: tocca al "
                f"responsabile. Per riprendere scrivi **nella issue #{linked[0]}**, con @ davanti: "
                f"`{executor} Decisione del responsabile: aggiorna il ramo con main e risolvi i "
                "conflitti`.")
        added = ["decisione"]
    else:
        ev = macchina.lavoro(gh.repo, linked[0], number, "ripresa", 0, executor,
                             RISOLVI.format(pr=number),
                             {"id": f"{linked[0]}-ripresa-conflitto-{pr['head']['sha'][:10]}"},
                             sha=pr["head"]["sha"])
        text = (f"**Conflitto con `main`** (ripresa automatica {sent + 1} di {CONFLITTI}): GitHub non "
                f"può aggiornare il ramo. Mandata alla macchina la ripresa a {executor.capitalize()}, "
                "che unisce `main` nel ramo e risolve i conflitti. "
                + ("`pronta` è tolta: torna" if "pronta" in labels else "`pronta` arriva")
                + " dopo la CI e la revisione del nuovo commit, e allora la pull request si unisce "
                f"da sola.\n\n{macchina.MANDATO}")
        added = []
    print(f"#{number}: in conflict with main: " + ("the owner decides" if added else "sent back to the executor"))
    if dry_run:
        return True
    if not added:
        macchina.manda("lavoro", ev, os.environ.get("MACCHINA_DISPATCH_TOKEN") or gh.token)
    gh.call("POST", f"/issues/{number}/comments", {"body": f"{text}\n{CONFLITTO}\n{head}"})
    if added and "decisione" not in labels:
        gh.call("POST", f"/issues/{number}/labels", {"labels": added})
    if "pronta" in labels:
        gh.call("DELETE", f"/issues/{number}/labels/pronta")
    return True


def conflitti(gh: GitHub, dry_run: bool) -> None:
    """Every open pull request in conflict with main goes back to its
    executor now (see the top of the file). Never stops the run."""
    if (os.environ.get("MOTORE_CATENA") or "").strip().lower() != "locale":
        return
    try:
        numbers = [p["number"] for p in gh.call("GET", "/pulls?state=open&per_page=100")
                   if not p.get("draft")]
        # After a merge GitHub works out again what can be merged, when asked.
        if any(gh.call("GET", f"/pulls/{n}").get("mergeable") is None for n in numbers):
            time.sleep(10)
    except (urllib.error.URLError, KeyError, ValueError) as failed:
        print(f"conflicts not looked at: {failed!r}", file=sys.stderr)
        return
    for number in numbers:
        try:
            conflitto(gh, number, dry_run, passata=True)
        except (urllib.error.URLError, macchina.Errore, KeyError, ValueError) as failed:
            print(f"#{number}: conflict not sent to the machine: {failed!r}", file=sys.stderr)


def tratta(gh: GitHub, number: int, dry_run: bool, auto: bool = False,
           aspetta: bool = False) -> int:
    """One pull request, then the label away, merged or not. An error of the
    API stops only this pull request, not the queue."""
    try:
        return unisci(gh, number, dry_run, auto, aspetta)
    except (urllib.error.URLError, KeyError, ValueError) as error:
        print(f"#{number}: {error!r}", file=sys.stderr)
        try:
            if conflitto(gh, number, dry_run):
                return 1
        except (urllib.error.URLError, macchina.Errore, KeyError, ValueError) as failed:
            print(f"#{number}: conflict not sent to the machine: {failed!r}", file=sys.stderr)
        if not auto:
            try:
                answer(gh, number, perche(gh, number, error), dry_run)
            except urllib.error.URLError as failed:
                print(f"#{number}: no comment: {failed!r}", file=sys.stderr)
        return 1
    finally:
        if not dry_run and not auto:
            try:
                gh.call("DELETE", f"/issues/{number}/labels/{LABEL}")
            except urllib.error.HTTPError:
                pass


def controlli(gh: GitHub, number: int) -> int:
    """--controlli: 0 when every check of the last commit is finished and
    green, 4 otherwise, printing what is missing."""
    runs = gh.check_runs(gh.call("GET", f"/pulls/{number}")["head"]["sha"])
    if stato_ci(runs, lambda r: False) == "verde":
        return 0
    missing = controlli_rossi(runs) or ["nessun controllo ancora finito"]
    print(", ".join(missing))
    return 4


def main(argv: list[str]) -> int:
    usage = f"usage: {argv[0]} <pr>|--coda|--pronta <pr>|--controlli <pr>"
    if len(argv) == 3 and argv[1] == "--controlli" and argv[2].isdigit():
        repo = os.environ.get("GITHUB_REPOSITORY", "Matleyx78/solid-space")
        return controlli(GitHub(repo, os.environ["GH_TOKEN"]), int(argv[2]))
    pronta = len(argv) == 3 and argv[1] == "--pronta" and argv[2].isdigit()
    if not pronta and (len(argv) != 2 or not (argv[1].isdigit() or argv[1] == "--coda")):
        print(usage, file=sys.stderr)
        return 2
    repo = os.environ.get("GITHUB_REPOSITORY", "Matleyx78/solid-space")
    gh = GitHub(repo, os.environ["GH_TOKEN"])
    dry_run = os.environ.get("DRY_RUN") == "1"
    status, done = 0, set()
    # Before waiting for any CI, and after every pull request (a merge makes
    # new conflicts): the others in conflict go back to their executors.
    conflitti(gh, dry_run)
    if pronta:
        # Silent like the hourly run, and never red on the pull request.
        number = int(argv[2])
        if automatici([gh.call("GET", f"/pulls/{number}")]):
            done.add(number)
            print(f"pronta: #{number}")
            tratta(gh, number, dry_run, auto=True, aspetta=True)
            conflitti(gh, dry_run)
    elif argv[1].isdigit():
        done.add(int(argv[1]))
        status = tratta(gh, int(argv[1]), dry_run)
        conflitti(gh, dry_run)
    while (number := prima_in_coda(gh.queue(), repo.split("/")[0], done)) is not None:
        done.add(number)
        print(f"queue: #{number}")
        tratta(gh, number, dry_run)
        conflitti(gh, dry_run)
    if pronta or argv[1] == "--coda":
        for number in automatici(gh.call("GET", "/pulls?state=open&per_page=100")):
            if number not in done:
                done.add(number)
                print(f"automatic: #{number}")
                tratta(gh, number, dry_run, auto=True)
                conflitti(gh, dry_run)
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv))
