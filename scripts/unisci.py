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
#    ("Revisione del contratto: da fare") the «Verbale della revisione del
#    contratto» (docs/CONTRATTI.md, «Le correzioni del contratto»);
# 2. every check of the last commit green, no `decisione`, the issue
#    «main rosso» closed, or cited in the description
#    of the pull request (the correction of main: then the branch is always
#    updated with main first, and its green CI is the proof);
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
#     python3 scripts/unisci.py <pr>     # that pull request, then the queue
#     python3 scripts/unisci.py --coda   # the queue only
#
# Environment: GH_TOKEN (the RELAY_PAT secret), GITHUB_REPOSITORY, DRY_RUN=1
# to only print.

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

API = "https://api.github.com"
SIGNED_OFF = "Signed-off-by: Matleyx78 <18114626+Matleyx78@users.noreply.github.com>"
PACKAGE_TITLE = re.compile(r"\[\d+\.\d+(?:\.\d+)?-PS?\d+[a-z]?\]")
CORRECTION = "Revisione del contratto: da fare"
REPORT = re.compile(r"^\s*\**Revisione di (Claude|Codex)\b", re.IGNORECASE | re.MULTILINE)
CORRECTION_REPORT = re.compile(r"^\s*\**Verbale della revisione del contratto", re.MULTILINE)
GREEN = {"success", "skipped", "neutral"}
LABEL = "AAA-UNISCI"
# The check of this very workflow (job "unisci" of unisci.yml) is on the head of
# the pull request too: in progress while it runs, red after a refusal. It is
# not a check of the pull request.
OWN_CHECKS = {"unisci"}
# How long the other workflows may still run after ci.yml, after an update
# with main (seconds), and how often to look.
ALL_CHECKS_MAX = 90 * 60
ALL_CHECKS_PAUSE = 60


def manca_revisione(pr: dict, labels: set[str], comments: list[str],
                    executor: str | None, package: bool = False) -> str | None:
    """Why the review is missing, or None when it is there. package: the
    issue of the pull request is a package (the title of a pull request
    does not always carry `[X.Y-PSN]`, as in #449, "(PS8)")."""
    if "pronta" not in labels:
        return "manca l'etichetta `pronta`"
    body = pr.get("body") or ""
    if CORRECTION in body and not any(CORRECTION_REPORT.search(c) for c in comments):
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

    def comments(self, number: int) -> list[str]:
        out: list[str] = []
        for page in range(1, 6):
            batch = self.call("GET", f"/issues/{number}/comments?per_page=100&page={page}")
            out += [c.get("body") or "" for c in batch]
            if len(batch) < 100:
                break
        return out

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

    def main_rosso(self) -> int | None:
        issues = self.call("GET", "/issues?state=open&per_page=100")
        return next((i["number"] for i in issues
                     if "pull_request" not in i and i["title"] == "main rosso"), None)


def answer(gh: GitHub, number: int, text: str, dry_run: bool) -> int:
    print(text)
    if not dry_run:
        gh.call("POST", f"/issues/{number}/comments",
                {"body": f"**{LABEL}** non eseguito: {text} Togli e rimetti l'etichetta per riprovare."})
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


def checks_ok(gh: GitHub, number: int, dry_run: bool) -> tuple[dict | None, int, bool]:
    """The pull request when it can go on, the exit status, and whether it is
    the correction of an open «main rosso» (then it is always updated with
    main before the merge)."""
    pr = gh.call("GET", f"/pulls/{number}")
    labels = {lab["name"] for lab in pr["labels"]}
    if "decisione" in labels:
        return None, answer(gh, number, "la pull request ha `decisione`.", dry_run), False
    red = controlli_rossi(gh.check_runs(pr["head"]["sha"]))
    if red:
        return None, answer(gh, number, "controlli non verdi: " + ", ".join(red) + ".", dry_run), False
    open_red = gh.main_rosso()
    if open_red and not cita(pr.get("body") or "", open_red):
        return None, answer(gh, number, f"la issue «main rosso» (#{open_red}) è aperta; se questa "
                            f"pull request corregge `main`, citala (#{open_red}) nella descrizione.",
                            dry_run), False
    return pr, 0, bool(open_red)


def unisci(gh: GitHub, number: int, dry_run: bool) -> int:
    pr = gh.call("GET", f"/pulls/{number}")
    labels = {lab["name"] for lab in pr["labels"]}
    if LABEL not in labels:
        print(f"#{number}: no {LABEL} any more (already done by the queue)")
        return 0
    if pr["state"] != "open":
        return answer(gh, number, "la pull request non è aperta.", dry_run)
    executor, package = gh.issue(pr.get("body") or "")
    why = manca_revisione(pr, labels, gh.comments(number), executor, package)
    if why:
        return answer(gh, number, why + ".", dry_run)
    pr, status, fixes_main = checks_ok(gh, number, dry_run)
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
            return answer(gh, number, "dopo l'aggiornamento con `main` la CI non è verde "
                          "o non è finita.", dry_run)
        pr, status, fixes_main = checks_ok(gh, number, dry_run)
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
        return answer(gh, number, f"GitHub ha rifiutato il merge ({error.code}).", dry_run)
    print(f"#{number} merged")
    return 0


def tratta(gh: GitHub, number: int, dry_run: bool) -> int:
    """One pull request, then the label away, merged or not. An error of the
    API stops only this pull request, not the queue."""
    try:
        return unisci(gh, number, dry_run)
    except (urllib.error.URLError, KeyError, ValueError) as error:
        print(f"#{number}: {error!r}", file=sys.stderr)
        return 1
    finally:
        if not dry_run:
            try:
                gh.call("DELETE", f"/issues/{number}/labels/{LABEL}")
            except urllib.error.HTTPError:
                pass


def main(argv: list[str]) -> int:
    if len(argv) != 2 or not (argv[1].isdigit() or argv[1] == "--coda"):
        print(f"usage: {argv[0]} <pr>|--coda", file=sys.stderr)
        return 2
    repo = os.environ.get("GITHUB_REPOSITORY", "Matleyx78/solid-space")
    gh = GitHub(repo, os.environ["GH_TOKEN"])
    dry_run = os.environ.get("DRY_RUN") == "1"
    status, done = 0, set()
    if argv[1].isdigit():
        done.add(int(argv[1]))
        status = tratta(gh, int(argv[1]), dry_run)
    while (number := prima_in_coda(gh.queue(), repo.split("/")[0], done)) is not None:
        done.add(number)
        print(f"queue: #{number}")
        tratta(gh, number, dry_run)
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv))
