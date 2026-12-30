#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 62575a3de45fd82d7fa7694a0232ae4a4158efcf
#
# Tells the machine of the chain that a workflow of a pull request finished
# (docs/adr/0027). Run by .github/workflows/ci-finita.yml.
#
# The event only wakes the machine up: whether the checks are green, and what
# comes next, the machine reads from GitHub. The annotations of the checks
# that are not green go with it, because the job token can read them and the
# tokens of the machine cannot.
#
# Environment: GH_TOKEN (the job token), MACCHINA_DISPATCH_TOKEN,
# MACCHINA_REPO, GITHUB_REPOSITORY, SHA, RUN_ID, CONCLUSIONE, EVENTO, PRS (the
# pull requests of the workflow run, JSON), DRY_RUN=1 to only print.

from __future__ import annotations

import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import macchina  # noqa: E402

GREEN = (None, "success", "neutral", "skipped")
MAX_LINES = 20


def righe(check_runs: list[dict], annotazioni) -> list[str]:
    """The lines of the checks that are not green: `annotazioni(run)` gives
    the annotations of one."""
    lines = []
    for run in check_runs:
        if run.get("conclusion") in GREEN:
            continue
        try:
            notes = annotazioni(run)
        except OSError as exc:  # a help, not a must
            print(f"annotations of {run['name']} not read: {exc}")
            notes = []
        for n in notes or []:
            lines.append(f"{run['name']}: {n.get('path', '')}:{n.get('start_line', '')} "
                         f"{n.get('message', '')}"[:300])
        if not notes:
            lines.append(f"{run['name']}: {run['conclusion']}")
    return lines[:MAX_LINES]


def main() -> int:
    repo = os.environ["GITHUB_REPOSITORY"]
    token = os.environ["GH_TOKEN"]
    sha = os.environ["SHA"]
    runs = macchina.call("GET", f"/repos/{repo}/commits/{sha}/check-runs?per_page=100",
                         token)["check_runs"]
    prs = json.loads(os.environ.get("PRS") or "[]") or []
    payload = {
        "repo": repo, "sha": sha, "pr": prs[0]["number"] if prs else None,
        "evento": os.environ.get("EVENTO", ""), "run_id": int(os.environ.get("RUN_ID") or 0),
        "conclusione": os.environ.get("CONCLUSIONE", ""),
        "annotazioni": righe(runs, lambda run: macchina.call(
            "GET", f"/repos/{repo}/check-runs/{run['id']}/annotations?per_page=50", token)),
    }
    print(json.dumps(payload, indent=1, ensure_ascii=False))
    if os.environ.get("DRY_RUN") == "1":
        return 0
    try:
        macchina.manda("ci-finita", payload, os.environ.get("MACCHINA_DISPATCH_TOKEN", ""))
    except macchina.Errore as exc:
        print(f"::error title=CI finita::{exc}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
