#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo scripts/rilancia.py (pull request #1205)
#
# Runs again the jobs of a CI run that GitHub cancelled without a machine for
# them (Tecnigrafo#1143, macOS; docs/DECISIONI.md, 2026-12-12). Run by
# .github/workflows/rilancia.yml when a run of the CI ends not green.
#
# A job counts when it is cancelled and its annotations say «not acquired»
# ("The job was not acquired by Runner of type hosted even after multiple
# attempts"). The run is started again (rerun-failed-jobs) only when every
# failed or cancelled job of it is such a job: a real failure is left alone,
# because running it again would not change it. At most RERUNS new attempts
# per run, so a commit gets three attempts in all.
#
#     python3 scripts/rilancia.py <run id> <run attempt>
#
# Environment: GH_TOKEN, GITHUB_REPOSITORY, DRY_RUN=1 to only print.

from __future__ import annotations

import json
import os
import sys
import urllib.request

API = "https://api.github.com"
NOT_ACQUIRED = "not acquired"
NOT_GREEN = {"failure", "cancelled", "timed_out", "startup_failure"}
RERUNS = 2


def da_rilanciare(jobs: list[dict], attempt: int, non_assegnato) -> bool:
    """True when the run must start again: some job is not green, every one
    of them was cancelled without a machine (`non_assegnato(job)`), and the
    run has had fewer than RERUNS new attempts."""
    bad = [j for j in jobs if j.get("conclusion") in NOT_GREEN]
    if not bad or attempt > RERUNS:
        return False
    return all(j["conclusion"] == "cancelled" and non_assegnato(j) for j in bad)


def call(method: str, path: str, token: str):
    req = urllib.request.Request(f"{API}/{path}", method=method, headers={
        "Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req) as resp:
        return json.loads(resp.read() or "null")


def main(argv: list[str]) -> int:
    if len(argv) != 3 or not argv[1].isdigit() or not argv[2].isdigit():
        print(f"usage: {argv[0]} <run id> <run attempt>", file=sys.stderr)
        return 2
    repo = os.environ.get("GITHUB_REPOSITORY", "Matleyx78/solid-space")
    token = os.environ["GH_TOKEN"]
    run, attempt = argv[1], int(argv[2])
    jobs = call("GET", f"repos/{repo}/actions/runs/{run}/attempts/{attempt}/jobs?per_page=100",
                token)["jobs"]

    def non_assegnato(job: dict) -> bool:
        # The id of a job is the id of its check run.
        notes = call("GET", f"repos/{repo}/check-runs/{job['id']}/annotations?per_page=50", token)
        return any(NOT_ACQUIRED in (n.get("message") or "") for n in notes or [])

    if not da_rilanciare(jobs, attempt, non_assegnato):
        print(f"run {run}, attempt {attempt}: nothing to run again")
        return 0
    names = ", ".join(j["name"] for j in jobs if j.get("conclusion") in NOT_GREEN)
    print(f"run {run}, attempt {attempt}: no machine for {names}: running it again")
    if os.environ.get("DRY_RUN") != "1":
        call("POST", f"repos/{repo}/actions/runs/{run}/rerun-failed-jobs", token)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
