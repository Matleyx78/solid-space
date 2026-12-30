# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 62575a3de45fd82d7fa7694a0232ae4a4158efcf
#
# Tests of what talks to the machine of the chain (docs/adr/0027): the scripts
# macchina.py, avvia.sh, passa.sh, ci_finita.py and riavvia.py. GitHub is a
# small server on this computer, which the Python scripts reach through
# GITHUB_API_URL and the shell scripts through a fake `gh`.
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

from __future__ import annotations

import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest import mock

SCRIPTS = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPTS))

import ci_finita  # noqa: E402
import macchina  # noqa: E402
import riavvia  # noqa: E402

OWNER = "Matleyx78"
REPO = "Matleyx78/tecnigrafo"
PRIVATO = "Matleyx78/macchina-catena"
SHA = "a" * 40

# `gh api <path> [--paginate] [--jq <filter>] [-f body=<text>]` on the server.
GH = r'''#!/usr/bin/env python3
import json, os, subprocess, sys, urllib.error, urllib.request
args = sys.argv[2:]
path, jq, body = None, None, None
while args:
    a = args.pop(0)
    if a == "--jq": jq = args.pop(0)
    elif a == "-f": body = {"body": args.pop(0).split("=", 1)[1]}
    elif a != "--paginate": path = a
req = urllib.request.Request(os.environ["GITHUB_API_URL"] + "/" + path,
    data=json.dumps(body).encode() if body else None,
    headers={"Authorization": "Bearer " + os.environ["GH_TOKEN"]})
try:
    out = urllib.request.urlopen(req).read().decode()
except urllib.error.HTTPError as exc:
    sys.exit(f"gh: HTTP {exc.code}")
if jq is None: print(out)
else: sys.exit(subprocess.run(["jq", "-r", jq], input=out, text=True).returncode)
'''


class Finto:
    """The state of the fake GitHub."""

    def __init__(self) -> None:
        self.items: dict[int, dict] = {}
        self.comments: dict[int, list[dict]] = {}
        self.variabile: str | int = "locale"     # the value, or an HTTP error
        self.dispatch: list[int] = []            # HTTP errors of the next events
        self.checks: list[dict] = []
        self.inviati: list[tuple[str, str, dict]] = []   # token, type, payload
        self.letture: list[str] = []

    def issue(self, n: int, body: str = "", labels=("agente:codex",), state: str = "open") -> None:
        self.items[n] = {"number": n, "body": body, "state": state, "title": f"issue {n}",
                         "labels": [{"name": lab} for lab in labels]}

    def pr(self, n: int, body: str, labels=(), state: str = "open") -> None:
        self.issue(n, body, labels, state)
        self.items[n] |= {"pull_request": {}, "head": {"sha": SHA, "ref": "ramo"}}

    def commento(self, n: int, body: str, login: str = OWNER, quando: str = "") -> dict:
        group = self.comments.setdefault(n, [])
        total = sum(len(c) for c in self.comments.values())
        c = {"id": total, "user": {"login": login}, "body": body,
             "created_at": quando or f"2026-12-25T10:{total:02d}:00Z"}
        group.append(c)
        return c

    def etichette(self, n: int) -> set[str]:
        return {lab["name"] for lab in self.items[n]["labels"]}

    def rispondi(self, method: str, path: str, token: str, body) -> tuple[int, object]:
        url = urllib.parse.urlparse(path)
        self.letture.append(f"{method} {url.path}")
        if url.path == f"/repos/{PRIVATO}/dispatches":
            if self.dispatch:
                return self.dispatch.pop(0), {}
            self.inviati.append((token, body["event_type"], body["client_payload"]))
            return 204, None
        rest = url.path.removeprefix(f"/repos/{REPO}")
        if rest == "/actions/variables/MOTORE_CATENA":
            if isinstance(self.variabile, int):
                return self.variabile, {}
            return 200, {"value": self.variabile}
        if rest == "/pulls":
            return 200, [i for i in self.items.values() if "head" in i and i["state"] == "open"]
        if rest.startswith("/commits/"):
            return 200, {"check_runs": self.checks}
        if rest.startswith("/check-runs/"):
            return 200, [{"path": "core/a.cpp", "start_line": 3, "message": "errore"}]
        m = re.fullmatch(r"/(issues|pulls)/(\d+)(/comments|/labels(?:/(.+))?)?", rest)
        if not m or int(m.group(2)) not in self.items:
            return 404, {}
        n, item = int(m.group(2)), self.items[int(m.group(2))]
        if m.group(1) == "pulls" and "head" not in item:
            return 404, {}
        if m.group(3) is None:
            return 200, item
        if m.group(3) == "/comments":
            if method == "POST":
                self.commento(n, body["body"])
                return 201, {"html_url": f"https://github.com/{REPO}/issues/{n}"}
            return 200, self.comments.get(n, [])
        if method == "DELETE":
            item["labels"] = [lab for lab in item["labels"] if lab["name"] != m.group(4)]
        elif method == "POST":
            item["labels"] += [{"name": lab} for lab in body["labels"]]
        return 200, item["labels"]


def marker(issue: int, ruolo: str, stato: str, giro: int = 0, pr: int | None = None,
           agente: str = "codex", sha: str = SHA, id_: str = "") -> str:
    return (f"**Macchina**: passo\n\n<!-- catena v1: id={id_ or f'{issue}-{ruolo}-g{giro}'} "
            f"catena={REPO}#{issue} pr={pr or '-'} ruolo={ruolo} giro={giro} agente={agente} "
            f"esecutore=codex sha={sha} stato={stato} tentativo=1 -->")


class ConServer(unittest.TestCase):
    def setUp(self) -> None:
        self.gh = gh = Finto()

        class Handler(BaseHTTPRequestHandler):
            def rispondi(self) -> None:
                size = int(self.headers.get("Content-Length") or 0)
                body = json.loads(self.rfile.read(size)) if size else None
                token = (self.headers.get("Authorization") or "").removeprefix("Bearer ")
                status, data = gh.rispondi(self.command, self.path, token, body)
                raw = b"" if data is None else json.dumps(data).encode()
                self.send_response(status)
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)

            do_GET = do_POST = do_DELETE = rispondi

            def log_message(self, *args) -> None:
                pass

        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01},
                         daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        # A clean environment: an agent that runs these tests has the variables
        # of its own chain (CATENA_LAVORO, MOTORE_CATENA, tokens).
        self.env = {"GITHUB_API_URL": f"http://127.0.0.1:{server.server_port}",
                    "GITHUB_REPOSITORY": REPO, "GH_TOKEN": "mio", "no_proxy": "127.0.0.1"}

    def lavori(self) -> list[dict]:
        return [p for _, tipo, p in self.gh.inviati if tipo == "lavoro"]

    def main(self, module, argv=None, **env) -> tuple[int, str]:
        out = io.StringIO()
        with mock.patch.dict(os.environ, self.env | env, clear=True), \
                mock.patch.object(macchina, "PAUSE", (0, 0)), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            status = module.main(argv) if argv else module.main()
        return status, out.getvalue()


class Marcatori(unittest.TestCase):
    def commento(self, body: str, quando: str = "2026-12-25T10:00:00Z", login: str = OWNER) -> dict:
        return {"login": login, "body": body, "created_at": quando}

    def test_reads_the_markers_of_the_owner_only(self):
        body = marker(10, "revisione", "avviato", 2, 20)
        got = macchina.marcatori([self.commento(body), self.commento(body, login="altro"),
                                  self.commento("<!-- catena v1: id=x catena=a/b#1 -->"),
                                  self.commento("<!-- catena v2: id=x -->")], OWNER)
        self.assertEqual([(m.id, m.ruolo, m.giro, m.pr, m.sha, m.stato) for m in got],
                         [("10-revisione-g2", "revisione", 2, 20, SHA, "avviato")])

    def test_state_of_the_chain(self):
        sent = self.commento(macchina.MANDATO, "2026-12-25T10:00:00Z")
        for comments, expected in (
                ([], None),
                ([self.commento("Presa in carico da Claude")], None),
                ([sent], "mandato"),
                ([self.commento(macchina.MANDATO, login=macchina.BOT)], "mandato"),
                ([self.commento(macchina.MANDATO, login="altro")], None),
                ([sent, self.commento(marker(10, "esecuzione", "avviato"), "2026-12-25T10:01:00Z")],
                 "avviato"),
                # The machine may be faster than the comment of the start.
                ([self.commento(marker(10, "esecuzione", "avviato"), "2026-12-25T09:59:58Z"), sent],
                 "avviato"),
                # An execution that ended in another pull request, then a new start.
                ([self.commento(marker(10, "esecuzione", "avviato"), "2026-12-25T08:00:00Z"), sent],
                 "mandato"),
                ([self.commento(marker(10, "analisi", "concluso"), "2026-12-25T09:59:58Z"), sent],
                 "mandato")):
            with self.subTest(expected=expected, n=len(comments)):
                self.assertEqual(macchina.stato(comments, OWNER), expected)


class Motore(ConServer):
    def test_variable_of_the_repository(self):
        for value, expected, said in (("locale", "locale", ""), ("github", "github", ""),
                                      (404, "github", "not set"), (403, "github", "WARNING")):
            with self.subTest(value=value):
                self.gh.variabile = value
                status, out = self.main(macchina, ["macchina.py", "motore"])
                self.assertEqual(status, 0)
                self.assertEqual(out.splitlines()[-1], expected)
                self.assertIn(said, out)

    def test_environment_first(self):
        status, out = self.main(macchina, ["macchina.py", "motore"], MOTORE_CATENA="github")
        self.assertEqual((status, out), (0, "github\n"))
        self.assertEqual(self.gh.letture, [])


class Lavoro(ConServer):
    ARGV = ["macchina.py", "lavoro", "10", "-", "esecuzione", "0", "codex", "Un\nmotivo @claude"]

    def test_job_and_comment(self):
        self.gh.issue(10)
        status, out = self.main(macchina, self.ARGV, MACCHINA_DISPATCH_TOKEN="macchina")
        self.assertEqual(status, 0, out)
        token, tipo, ev = self.gh.inviati[0]
        self.assertEqual((token, tipo), ("macchina", "lavoro"))
        self.assertEqual(ev, {"repo": REPO, "issue": 10, "pr": None, "ruolo": "esecuzione", "giro": 0,
                              "agente": "codex", "sha": None, "motivo": "Un motivo @claude",
                              "opzioni": {}})
        text = self.gh.comments[10][0]["body"]
        self.assertIn(macchina.MANDATO, text)
        self.assertNotIn("@", text)

    def test_tried_again_when_github_is_down(self):
        self.gh.issue(10)
        self.gh.dispatch = [502, 503]
        self.assertEqual(self.main(macchina, self.ARGV)[0], 0)
        self.assertEqual(len(self.gh.inviati), 1)

    def test_no_comment_when_the_job_is_not_sent(self):
        self.gh.issue(10)
        for errors, said in (([401], "expired"), ([500, 500, 500], "run it again")):
            with self.subTest(errors=errors):
                self.gh.dispatch = list(errors)
                status, out = self.main(macchina, self.ARGV)
                self.assertEqual(status, 1)
                self.assertIn(said, out)
        self.assertEqual((self.gh.inviati, self.gh.comments), ([], {}))

    def test_bad_arguments(self):
        self.assertEqual(self.main(macchina, self.ARGV[:-1])[0], 2)
        bad = self.ARGV.copy()
        bad[4] = "merge"
        self.assertEqual(self.main(macchina, bad)[0], 1)
        self.assertEqual(self.gh.inviati, [])


@unittest.skipUnless(shutil.which("jq") and shutil.which("bash"), "needs bash and jq")
class Shell(ConServer):
    def setUp(self) -> None:
        super().setUp()
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        for name in ("avvia.sh", "passa.sh", "macchina.py", "catena.py"):
            shutil.copy(SCRIPTS / name, self.dir / name)
        # The checks of the CI have their own tests (unisci_test.py).
        (self.dir / "unisci.py").write_text(
            "import os, sys\nprint('CI')\nsys.exit(int(os.environ.get('CI_FINTA', '0')))\n")
        (self.dir / "gh").write_text(GH)
        (self.dir / "gh").chmod(0o755)

    def run_(self, script: str, *args: str, **env) -> subprocess.CompletedProcess:
        full = self.env | {"PATH": f"{self.dir}:{os.environ['PATH']}", "HOME": str(self.dir)} | env
        return subprocess.run(["bash", str(self.dir / script), *args], env=full,
                              capture_output=True, text=True)

    def scritti(self) -> list[str]:
        return [c["body"] for group in self.gh.comments.values() for c in group]


class Avvia(Shell):
    def test_github_writes_the_mention(self):
        self.gh.issue(10, "**Modello e impegno:** medio (Opus 5.5 medio); impegno alto\n",
                      labels=("agente:claude",))
        for value in ("github", 404, 403):
            with self.subTest(value=value):
                self.gh.comments.clear()
                self.gh.variabile = value
                done = self.run_("avvia.sh", "10", "Motivo.")
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertTrue(self.scritti()[0].startswith(
                    "@claude [modello: opus] [impegno: alto] Leggi AGENTS.md"))
                self.assertEqual("WARNING" in done.stderr, value == 403)
        self.assertEqual(self.gh.inviati, [])

    def test_machine_gets_the_execution(self):
        self.gh.issue(10)
        done = self.run_("avvia.sh", "10", "Motivo.")
        self.assertEqual(done.returncode, 0, done.stderr)
        ev = self.lavori()[0]
        self.assertEqual((ev["issue"], ev["pr"], ev["ruolo"], ev["agente"], ev["motivo"], ev["opzioni"]),
                         (10, None, "esecuzione", "codex", "Motivo.", {}))
        self.assertEqual(len(self.scritti()), 1)
        self.assertNotIn("@", self.scritti()[0])

    def test_after_a_merge_and_new_attempt(self):
        self.gh.issue(10)
        self.run_("avvia.sh", "10", "Unita.", DOPO_PR="33")
        self.run_("avvia.sh", "10", RIAVVIO="1")
        self.assertEqual([e["opzioni"] for e in self.lavori()], [{"dopo": 33}, {"riavvio": 1}])

    def test_decision_is_a_resumption(self):
        self.gh.issue(10, labels=("agente:codex", "decisione"))
        self.run_("avvia.sh", "10", DOPO_PR="33")
        self.run_("avvia.sh", "10")
        first, second = self.lavori()
        self.assertEqual((first["ruolo"], first["opzioni"]), ("ripresa", {"id": "10-ripresa-dopo-33"}))
        self.assertRegex(second["opzioni"]["id"], r"^10-ripresa-\d+$")

    def test_not_started(self):
        self.gh.issue(5)
        cases = {"waits for": dict(body="**Dipende da:** #5"),
                 "held": dict(labels=("agente:codex", "AA-Presa in carico")),
                 "ferma": dict(labels=("agente:codex", "ferma")),
                 "closed": dict(state="closed")}
        for said, kw in cases.items():
            with self.subTest(said=said):
                self.gh.issue(10, **kw)
                done = self.run_("avvia.sh", "10")
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertIn(said, done.stdout)
        self.assertEqual((self.gh.inviati, self.scritti()), ([], []))

    def test_dry_run_and_agent_of_the_machine(self):
        self.gh.issue(10)
        self.assertIn("would send", self.run_("avvia.sh", "10", DRY_RUN="1").stdout)
        self.assertEqual(self.run_("avvia.sh", "10", CATENA_LAVORO="1").returncode, 0)
        self.assertEqual((self.gh.inviati, self.scritti()), ([], []))


class Passa(Shell):
    def setUp(self) -> None:
        super().setUp()
        self.gh.issue(10)                      # codex executes, claude reviews
        self.gh.pr(20, "Closes #10")

    def test_github_writes_the_mention(self):
        self.gh.variabile = "github"
        done = self.run_("passa.sh", "claude", "20", "revisione", "1")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertTrue(self.gh.comments[20][0]["body"].startswith("@claude [modello: opus]"))
        self.assertEqual(self.gh.inviati, [])

    def test_machine_gets_every_hand_over(self):
        for args, expected in (
                (("claude", "20", "revisione", "2"), (10, 20, "revisione", 2, "claude")),
                (("codex", "20", "correzioni", "2"), (10, 20, "correzioni", 2, "codex")),
                (("claude", "20", "analisi"), (10, 20, "analisi", 0, "claude")),
                (("claude", "20", "smistamento"), (10, 20, "smistamento", 0, "claude")),
                (("claude", "10", "smistamento"), (10, None, "smistamento", 0, "claude"))):
            with self.subTest(args=args):
                self.gh.inviati.clear()
                done = self.run_("passa.sh", *args)
                self.assertEqual(done.returncode, 0, done.stderr)
                ev = self.lavori()[0]
                self.assertEqual((ev["issue"], ev["pr"], ev["ruolo"], ev["giro"], ev["agente"]), expected)
        self.assertFalse(any("@" in text for text in self.scritti()))

    def test_triage_of_a_review_has_its_round(self):
        done = self.run_("passa.sh", "codex", "20", "smistamento")
        self.assertEqual(done.returncode, 1)
        self.gh.commento(20, "Revisione di Claude\nGiro di revisione: 1")
        self.gh.commento(20, "Revisione di Claude\nGiro di revisione: 2")
        self.assertEqual(self.run_("passa.sh", "codex", "20", "smistamento").returncode, 0)
        self.assertEqual(self.lavori()[0]["giro"], 2)

    def test_correction_of_the_specs(self):
        self.gh.pr(21, "Correzione\n\nAvvia dopo il merge: #10\n")
        self.assertEqual(self.run_("passa.sh", "claude", "21", "revisione", "1").returncode, 0)
        self.assertEqual((self.lavori()[0]["issue"], self.lavori()[0]["pr"]), (10, 21))

    def test_refused(self):
        self.gh.pr(22, "Chiusura della tappa")
        for args, env, status in (
                (("claude", "20", "revisione", "1"), {"CI_FINTA": "4"}, 4),
                (("codex", "20", "revisione", "1"), {}, 1),       # the executor
                (("claude", "20", "correzioni", "1"), {}, 1),     # the reviewer
                (("claude", "22", "revisione", "1"), {}, 1),      # no issue
                (("claude", "20", "revisione", "1"), {"CATENA_LAVORO": "1"}, 0)):
            with self.subTest(args=args):
                self.assertEqual(self.run_("passa.sh", *args, **env).returncode, status)
        self.assertEqual((self.gh.inviati, self.scritti()), ([], []))


class CiFinita(ConServer):
    ENV = {"SHA": SHA, "RUN_ID": "77", "CONCLUSIONE": "failure", "EVENTO": "pull_request",
           "PRS": '[{"number": 20}]', "MACCHINA_DISPATCH_TOKEN": "macchina"}

    def test_event_with_the_annotations(self):
        self.gh.checks = [{"id": 1, "name": "Verifica", "conclusion": "success"},
                          {"id": 2, "name": "Linux", "conclusion": "failure"},
                          {"id": 3, "name": "macOS", "conclusion": None}]
        status, out = self.main(ci_finita, **self.ENV)
        self.assertEqual(status, 0, out)
        token, tipo, ev = self.gh.inviati[0]
        self.assertEqual((token, tipo), ("macchina", "ci-finita"))
        self.assertEqual(ev, {"repo": REPO, "sha": SHA, "pr": 20, "evento": "pull_request",
                              "run_id": 77, "conclusione": "failure",
                              "annotazioni": ["Linux: core/a.cpp:3 errore"]})

    def test_no_pull_request_and_no_token(self):
        self.assertEqual(self.main(ci_finita, **self.ENV | {"PRS": "[]"})[0], 0)
        self.assertIsNone(self.gh.inviati[0][2]["pr"])
        self.assertEqual(self.main(ci_finita, **self.ENV | {"MACCHINA_DISPATCH_TOKEN": ""})[0], 1)


class Riavvia(ConServer):
    def riavvia(self, numero: int = 10, body: str = "/riavvia", **env) -> str:
        status, out = self.main(riavvia, NUMERO=str(numero), BODY=body,
                                **{"MACCHINA_DISPATCH_TOKEN": "macchina"} | env)
        self.status = status
        return out

    def test_command(self):
        self.assertEqual(riavvia.comando("/riavvia"), "")
        self.assertEqual(riavvia.comando("/riavvia main è verde\r\naltro"), "main è verde")
        self.assertIsNone(riavvia.comando("/riavviato"))
        self.assertIsNone(riavvia.comando(""))

    def test_issue_never_started(self):
        self.gh.issue(10)
        self.riavvia(body="/riavvia dal telefono")
        ev = self.lavori()[0]
        self.assertEqual((ev["ruolo"], ev["agente"], ev["motivo"], ev["opzioni"]),
                         ("esecuzione", "codex", "dal telefono", {"riavvio": 1}))
        self.assertIn(macchina.MANDATO, self.gh.comments[10][-1]["body"])

    def test_someone_else_is_at_work(self):
        self.gh.issue(10, labels=("agente:codex", "AA-Presa in carico"))
        self.riavvia()
        self.assertEqual(self.gh.inviati, [])

    def test_stopped_job_from_the_issue_and_from_the_pull_request(self):
        for numero in (10, 20):
            with self.subTest(numero=numero):
                self.gh.inviati.clear()
                self.gh.issue(10, labels=("agente:codex", "ferma"))
                self.gh.pr(20, "Closes #10", labels=("ferma",))
                self.gh.comments = {}
                self.gh.commento(10, marker(10, "esecuzione", "avviato"))
                self.gh.commento(20, marker(10, "revisione", "interrotto", 2, 20, "claude"))
                self.riavvia(numero)
                ev = self.lavori()[0]
                self.assertEqual((ev["issue"], ev["pr"], ev["ruolo"], ev["giro"], ev["agente"], ev["sha"],
                                  ev["opzioni"]), (10, 20, "revisione", 2, "claude", SHA,
                                                   {"id": "10-revisione-g2", "riavvio": 1}))
                self.assertNotIn("ferma", self.gh.etichette(10) | self.gh.etichette(20))

    def test_waiting_for_the_ci(self):
        self.gh.issue(10)
        self.gh.pr(20, "Closes #10")
        self.gh.commento(20, marker(10, "esecuzione", "attesa-ci", 0, 20))
        self.riavvia()
        self.assertEqual([(t, p["sha"], p["pr"]) for _, t, p in self.gh.inviati],
                         [("ci-finita", SHA, 20)])

    def test_nothing_to_do(self):
        self.gh.pr(20, "Closes #10")
        for labels, stato in ((("agente:codex", "decisione", "ferma"), "interrotto"),
                              (("agente:codex", "ferma"), "concluso")):
            with self.subTest(stato=stato):
                self.gh.issue(10, labels=labels)
                self.gh.commento(20, marker(10, "revisione", stato, 1, 20))
                self.riavvia()
                self.assertEqual(self.gh.inviati, [])
                self.assertIn("ferma", self.gh.etichette(10))
        self.gh.issue(10, state="closed")
        self.assertIn("chiusa", self.riavvia())
        self.assertEqual(self.gh.inviati, [])

    def test_correction_belongs_to_the_chain_that_wrote_it(self):
        self.gh.issue(10)
        self.gh.issue(11)
        self.gh.pr(21, "Avvia dopo il merge: #10\nAvvia dopo il merge: #11\n")
        self.gh.commento(21, marker(11, "revisione", "interrotto", 1, 21, "claude"))
        self.riavvia(21)
        self.assertEqual(self.lavori()[0]["issue"], 11)
        self.gh.inviati.clear()
        self.riavvia(10)
        self.assertEqual((self.lavori()[0]["ruolo"], self.lavori()[0]["pr"]), ("esecuzione", None))

    def test_pull_request_without_a_chain(self):
        self.gh.pr(22, "Chiusura della tappa")
        self.assertIn("non chiude nessuna issue", self.riavvia(22))

    def test_ferma_comes_back_when_nothing_was_sent(self):
        self.gh.issue(10, labels=("agente:codex", "ferma"))
        self.gh.dispatch = [401]
        self.riavvia()
        self.assertEqual(self.status, 1)
        self.assertIn("ferma", self.gh.etichette(10))
        self.assertNotIn(macchina.MANDATO, self.gh.comments[10][-1]["body"])


if __name__ == "__main__":
    unittest.main()
