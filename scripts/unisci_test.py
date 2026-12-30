# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 349fb4adff2b9be5c74c066cb6cc524421eb8886
#
# Tests of scripts/unisci.py, without network: the checks of the merge
# label AAA-UNISCI (the common guide, A3).
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

from __future__ import annotations

import os
import sys
import unittest
import urllib.error
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import macchina  # noqa: E402
import unisci  # noqa: E402

PACKAGE = {"title": "[0.4-PS5] geom2d: fitSpline", "body": "Closes #10"}
REPORT = "Revisione di Claude\n\nGiro di revisione: 2\n\nNessuna segnalazione."


class Revisione(unittest.TestCase):
    def test_package_with_report_of_the_other_agent(self):
        self.assertIsNone(unisci.manca_revisione(PACKAGE, {"pronta"}, [REPORT], "codex"))

    def test_package_needs_pronta_and_a_report(self):
        self.assertIn("pronta", unisci.manca_revisione(PACKAGE, set(), [REPORT], "codex"))
        self.assertIn("Revisione di", unisci.manca_revisione(PACKAGE, {"pronta"}, ["Presa in carico"],
                                                             "codex"))

    def test_report_of_the_executor_is_not_enough(self):
        why = unisci.manca_revisione(PACKAGE, {"pronta"}, [REPORT], "claude")
        self.assertIn("esecutore", why)

    def test_correction_of_the_contract_needs_its_report(self):
        pr = {"title": "docs(geom2d): contract", "body": "Revisione del contratto: da fare\n"}
        self.assertIn("Verbale", unisci.manca_revisione(pr, {"pronta"}, [], None))
        self.assertIsNone(unisci.manca_revisione(
            pr, {"pronta"}, ["**Verbale della revisione del contratto**\n\n- [x] offset"], None))

    def test_references_and_others_need_pronta(self):
        rt = {"title": "test(corpus): fillet [0.4-RS16b]", "body": "Avvia dopo il merge: #10"}
        self.assertIsNone(unisci.manca_revisione(rt, {"pronta"}, [], "claude"))
        self.assertIsNotNone(unisci.manca_revisione(rt, set(), [], "claude"))


class RevisioneDelContratto(unittest.TestCase):
    """No change of the contract is merged without the report, whatever the
    label that started the merge."""

    VERBALE = "**Verbale della revisione del contratto**\n\nGiro di revisione: 1\n\n- [x] offset"

    def test_title_of_the_review_of_the_contract(self):
        for title in ("[0.5-CS] Applica le decisioni", "[0.3-C] Applica le decisioni"):
            pr = {"title": title, "body": "Closes #1\n"}
            self.assertIn("Verbale", unisci.manca_revisione(pr, {"pronta"}, [], None))
            self.assertIsNone(unisci.manca_revisione(pr, {"pronta"}, [self.VERBALE], None))

    def merge(self, auto, label, comments, title="[0.5-PS3] Correzione"):
        pr = {"number": 7, "state": "open", "title": title, "labels": [{"name": label}, {"name": "pronta"}],
              "body": "**Revisione del contratto: da fare**\n\nCloses #10\n", "head": {"sha": "a" * 40}}

        class Gh:
            repo, token = "Matleyx78/solid-space", "tok"
            written = []

            def call(self, method, path, body=None):
                assert method == "GET" or path.endswith("/comments"), (method, path)
                if method == "POST":
                    self.written.append(body["body"])
                return pr

            def grezzi(self, number):
                return [{"user": {"login": "Matleyx78"}, "body": c, "created_at": "2026-12-30T08:00:00Z"}
                        for c in comments]

            def comments(self, number):
                return comments

            def issue(self, body):
                return "claude", False

        with mock.patch.object(unisci, "ci_pronta", return_value=False) as ci:
            unisci.unisci(Gh(), 7, False, auto=auto, aspetta=auto)
        return ci.called

    def test_never_merged_without_the_report(self):
        review = "**Revisione di Codex**\n\nGiro di revisione: 1"
        for auto, label in ((True, "media"), (False, "AAA-UNISCI")):
            with self.subTest(auto=auto):
                self.assertFalse(self.merge(auto, label, [review]))
                self.assertTrue(self.merge(auto, label, [review, self.VERBALE]))


class PacchettoDallaIssue(unittest.TestCase):
    def test_package_title_without_brackets(self):
        # #449: "feat(geom2d): intersect di curve qualsiasi (PS8)".
        pr = {"title": "feat(geom2d): intersect di curve qualsiasi (PS8)", "body": "Closes #385"}
        self.assertIsNone(unisci.manca_revisione(pr, {"pronta"}, [], "codex"))
        self.assertIn("Revisione di",
                      unisci.manca_revisione(pr, {"pronta"}, [], "codex", package=True))
        self.assertIsNone(unisci.manca_revisione(pr, {"pronta"}, [REPORT], "codex", package=True))


class Altro(unittest.TestCase):
    def test_red_or_running_checks(self):
        runs = [{"id": 1, "name": "Linux", "status": "completed", "conclusion": "success"},
                {"id": 2, "name": "Fuzz", "status": "completed", "conclusion": "skipped"},
                {"id": 3, "name": "Windows", "status": "in_progress", "conclusion": None},
                {"id": 4, "name": "Tecnigrafo core", "status": "completed",
                 "conclusion": "failure"}]
        self.assertEqual(unisci.controlli_rossi(runs),
                         ["Windows (in_progress)", "Tecnigrafo core (failure)"])

    def test_cancelled_duplicate_does_not_count(self):
        # Two runs of one check on one commit (Tecnigrafo#1074): the older one
        # cancelled, the newer one green.
        runs = [{"id": 1, "name": "Tecnigrafo core", "status": "completed",
                 "conclusion": "cancelled"},
                {"id": 2, "name": "Tecnigrafo core", "status": "completed",
                 "conclusion": "success"},
                {"id": 3, "name": "Linux", "status": "completed", "conclusion": "success"}]
        self.assertEqual(unisci.controlli_rossi(runs), [])
        runs[1]["conclusion"] = "failure"
        self.assertEqual(unisci.controlli_rossi(runs), ["Tecnigrafo core (failure)"])

    def test_own_job_does_not_count(self):
        # Tecnigrafo#1076: the job of unisci.yml, running or refused, is on the head too.
        runs = [{"id": 1, "name": "Linux", "status": "completed", "conclusion": "success"},
                {"id": 2, "name": "unisci", "status": "in_progress", "conclusion": None},
                {"id": 3, "name": "unisci", "status": "completed", "conclusion": "failure"}]
        self.assertEqual(unisci.controlli_rossi(runs), [])

    def test_only_documents_on_main_need_no_update(self):
        self.assertFalse(unisci.tocca_codice(["docs/DECISIONI.md", "README.md"]))
        self.assertTrue(unisci.tocca_codice(["docs/DECISIONI.md", "geom2d/src/spline.cpp"]))
        self.assertTrue(unisci.tocca_codice(["tests/corpus/spline/a.json"]))

    def test_message_signed_once(self):
        msg = unisci.messaggio(["feat(geom2d): add spline\n\nAssisted-by: Codex",
                                "fix: review\n\n" + unisci.SIGNED_OFF])
        self.assertEqual(msg.count(unisci.SIGNED_OFF), 1)
        self.assertTrue(msg.endswith(unisci.SIGNED_OFF))
        self.assertIn("* feat(geom2d): add spline", msg)
        self.assertEqual(unisci.messaggio(["one commit"]), "one commit\n\n" + unisci.SIGNED_OFF)


class Coda(unittest.TestCase):
    # Tecnigrafo#1159: a waiting run cancelled by GitHub leaves its label; the queue
    # takes it, in the order the owner put the labels.

    def test_oldest_label_first(self):
        candidates = [(12, "2026-12-05T09:56:50Z", "Matleyx78"),
                      (10, "2026-12-05T08:10:43Z", "Matleyx78"),
                      (11, "2026-12-05T08:11:21Z", "Matleyx78")]
        self.assertEqual(unisci.prima_in_coda(candidates, "Matleyx78", set()), 10)
        self.assertEqual(unisci.prima_in_coda(candidates, "Matleyx78", {10}), 11)
        self.assertIsNone(unisci.prima_in_coda(candidates, "Matleyx78", {10, 11, 12}))

    def test_only_the_owner_label(self):
        candidates = [(10, "2026-12-05T08:00:00Z", "someone"), (11, None, None),
                      (12, "2026-12-05T09:00:00Z", "matleyx78")]
        self.assertEqual(unisci.prima_in_coda(candidates, "Matleyx78", set()), 12)
        self.assertIsNone(unisci.prima_in_coda(candidates[:2], "Matleyx78", set()))


class MainRosso(unittest.TestCase):
    def test_the_correction_cites_the_issue(self):
        # Tecnigrafo#1157 corrected main while Tecnigrafo#1155 was open.
        self.assertTrue(unisci.cita("Corregge main rosso (#1155).", 1155))
        self.assertTrue(unisci.cita("https://github.com/Matleyx78/solid-space/issues/1155", 1155))
        self.assertFalse(unisci.cita("Closes #11550", 1155))
        self.assertFalse(unisci.cita("Closes #1102\n\nAvvia dopo il merge: #1103", 1155))
        self.assertFalse(unisci.cita("", 1155))


class AttesaDiTutti(unittest.TestCase):
    def test_other_workflows_still_running(self):
        # Tecnigrafo#1138: ci.yml finished, another workflow not yet.
        runs = [{"id": 1, "name": "Linux", "status": "completed", "conclusion": "success"},
                {"id": 2, "name": "Tecnigrafo core", "status": "in_progress", "conclusion": None},
                {"id": 3, "name": "Commit addresses", "status": "queued", "conclusion": None},
                {"id": 4, "name": "unisci", "status": "in_progress", "conclusion": None}]
        self.assertEqual(unisci.in_corso(runs), ["Tecnigrafo core", "Commit addresses"])
        runs[1]["status"] = runs[2]["status"] = "completed"
        self.assertEqual(unisci.in_corso(runs), [])


def run(id_, name, status="completed", conclusion="success", url=""):
    return {"id": id_, "name": name, "status": status, "conclusion": conclusion,
            "details_url": url}


class StatoCi(unittest.TestCase):
    # Tecnigrafo#1143, macOS: a job cancelled because GitHub found no machine is not a
    # red CI; running checks are not a red CI either.

    def test_green(self):
        runs = [run(1, "Linux"), run(2, "Fuzz", conclusion="skipped")]
        self.assertEqual(unisci.stato_ci(runs, lambda r: False), "verde")

    def test_running_or_not_started(self):
        self.assertEqual(unisci.stato_ci([run(1, "Linux", "queued", None)], lambda r: False),
                         "in_corso")
        # Tecnigrafo#1138: pushed a few seconds ago, nothing finished yet.
        self.assertEqual(unisci.stato_ci([], lambda r: False), "in_corso")
        self.assertEqual(unisci.stato_ci([run(1, "Fuzz", conclusion="skipped")], lambda r: False),
                         "in_corso")

    def test_cancelled_without_a_machine(self):
        runs = [run(1, "Linux"), run(2, "macOS (Apple Clang, Release)", conclusion="cancelled")]
        self.assertEqual(unisci.stato_ci(runs, lambda r: r["id"] == 2), "non_assegnati")
        self.assertEqual(unisci.stato_ci(runs, lambda r: False), "rossi")

    def test_a_real_failure_wins(self):
        runs = [run(1, "Linux", conclusion="failure"),
                run(2, "macOS (Apple Clang, Release)", conclusion="cancelled")]
        self.assertEqual(unisci.stato_ci(runs, lambda r: True), "rossi")

    def test_run_of_a_check(self):
        url = "https://github.com/Matleyx78/solid-space/actions/runs/4711/job/815"
        self.assertEqual(unisci.run_id(run(1, "macOS", url=url)), 4711)
        self.assertIsNone(unisci.run_id(run(1, "macOS")))


class ErroreDiGitHub(unittest.TestCase):
    """An API call that fails must not leave the pull request without a word."""

    class Finto:
        def __init__(self, mergeable, comment_fails=False):
            self.mergeable, self.comment_fails = mergeable, comment_fails
            self.comments, self.deleted = [], []

        def call(self, method, path, body=None):
            if method == "POST":
                if self.comment_fails:
                    raise urllib.error.URLError("down")
                self.comments.append(body["body"])
            if method == "DELETE":
                self.deleted.append(path)
            return {"mergeable": self.mergeable}

    def run_tratta(self, gh, auto=False):
        error = urllib.error.HTTPError("url", 422, "Unprocessable Entity", None, None)
        with mock.patch.object(unisci, "unisci", side_effect=error):
            self.assertEqual(unisci.tratta(gh, 7, False, auto), 1)

    def test_conflict_with_main_is_said(self):
        gh = self.Finto(mergeable=False)
        self.run_tratta(gh)
        self.assertEqual(len(gh.comments), 1)
        self.assertIn("conflitto con `main`", gh.comments[0])
        # The comment is written as the owner: it must not call an agent.
        self.assertNotIn("@", gh.comments[0])
        self.assertEqual(gh.deleted, ["/issues/7/labels/AAA-UNISCI"])

    def test_another_error_is_said_with_its_code(self):
        gh = self.Finto(mergeable=True)
        self.run_tratta(gh)
        self.assertIn("422", gh.comments[0])
        self.assertNotIn("conflitto", gh.comments[0])

    def test_the_automatic_merge_stays_silent(self):
        gh = self.Finto(mergeable=False)
        self.run_tratta(gh, auto=True)
        self.assertEqual((gh.comments, gh.deleted), ([], []))

    def test_the_label_goes_even_without_the_comment(self):
        gh = self.Finto(mergeable=False, comment_fails=True)
        self.run_tratta(gh)
        self.assertEqual(gh.deleted, ["/issues/7/labels/AAA-UNISCI"])


class Automatico(unittest.TestCase):
    # Tecnigrafo#1197, pista 1b: every hour the pull requests with `pronta`, without the
    # labels that keep them out.

    def test_candidates(self):
        def pull(n, *labels, draft=False):
            return {"number": n, "draft": draft, "labels": [{"name": x} for x in labels]}
        pulls = [pull(12, "pronta"), pull(10, "pronta"), pull(11),
                 pull(13, "pronta", "ferma"), pull(14, "pronta", "decisione"),
                 pull(15, "pronta", "AAA-UNISCI"), pull(16, "pronta", "avvia-da-chat"),
                 pull(17, "pronta", draft=True)]
        self.assertEqual(unisci.automatici(pulls), [10, 12])


def marker(stato, ruolo="revisione", agente="claude"):
    return (f"**Macchina**: x\n\n<!-- catena v1: id=10-{ruolo}-g2 catena=Matleyx78/tecnigrafo#10 pr=7 "
            f"ruolo={ruolo} giro=2 agente={agente} esecutore=codex sha={'a' * 40} stato={stato} "
            "tentativo=1 -->")


class Conflitto(unittest.TestCase):
    """docs/adr/0027: with the machine of the chain a pull
    request in conflict with main goes back to its executor by itself."""

    class Finto:
        repo, token = "Matleyx78/tecnigrafo", "tok"

        def __init__(self, mergeable=False, labels=("pronta",), body="Closes #10", comments=(),
                     executor="codex", draft=False, issue_labels=()):
            self.pr = {"number": 7, "state": "open", "mergeable": mergeable, "body": body, "draft": draft,
                       "head": {"sha": "b" * 40}, "labels": [{"name": x} for x in labels]}
            self.raw = [{"user": {"login": login}, "body": text, "created_at": f"2026-12-29T10:{i:02d}:00Z"}
                        for i, (login, text) in enumerate(comments)]
            self.executor = executor
            self.issue_labels = issue_labels
            self.written, self.labels, self.deleted = [], [], []

        def call(self, method, path, body=None):
            if method == "POST" and path.endswith("/comments"):
                self.written.append(body["body"])
            elif method == "POST":
                self.labels += body["labels"]
            elif method == "DELETE":
                self.deleted.append(path)
            elif path == "/issues/10":
                return {"labels": [{"name": x} for x in self.issue_labels]}
            return self.pr

        def grezzi(self, number):
            return self.raw

        def issue(self, body):
            return self.executor, True

    def run_conflitto(self, gh, motore="locale", dry_run=False, passata=False,
                      ora="2026-12-29T13:00:00Z"):
        self.sent = []
        env = {"MOTORE_CATENA": motore, "MACCHINA_DISPATCH_TOKEN": "disp"}
        with mock.patch.dict(os.environ, env), mock.patch.object(unisci.time, "sleep"), \
                mock.patch.object(unisci.time, "time", lambda: macchina.secondi(ora)), \
                mock.patch.object(macchina, "manda", lambda *a: self.sent.append(a)):
            return unisci.conflitto(gh, 7, dry_run, passata)

    def test_goes_back_to_the_executor(self):
        gh = self.Finto(comments=[("Matleyx78", marker("concluso"))])
        self.assertTrue(self.run_conflitto(gh))
        [(tipo, ev, token)] = self.sent
        self.assertEqual((tipo, token), ("lavoro", "disp"))
        self.assertEqual((ev["issue"], ev["pr"], ev["ruolo"], ev["giro"], ev["agente"], ev["sha"]),
                         (10, 7, "ripresa", 0, "codex", "b" * 40))
        self.assertEqual(ev["opzioni"], {"id": "10-ripresa-conflitto-" + "b" * 10})
        self.assertIn("#7 è in conflitto con main", ev["motivo"])
        self.assertLess(len(unisci.RISOLVI.format(pr=99999)), 300)  # macchina.lavoro cuts there
        [text] = gh.written
        self.assertIn("ripresa automatica 1 di 3", text)
        self.assertIn(macchina.MANDATO, text)
        self.assertIn(unisci.CONFLITTO, text)
        self.assertIn(unisci.TESTA.format(sha="b" * 40), text)
        self.assertIn("`pronta` è tolta: torna dopo la CI", text)
        # Written as the owner: it must not call an agent.
        self.assertNotIn("@", text)
        self.assertEqual((gh.deleted, gh.labels), (["/issues/7/labels/pronta"], []))
        # The chain counts as sent until the machine writes its marker.
        gh.raw.append({"user": {"login": "Matleyx78"}, "body": text, "created_at": "2026-12-29T11:00:00Z"})
        self.assertEqual(macchina.stato(macchina.semplici(gh.raw), "Matleyx78"), "mandato")

    def test_only_with_the_machine(self):
        gh = self.Finto()
        self.assertFalse(self.run_conflitto(gh, motore="github"))
        self.assertFalse(self.run_conflitto(gh, motore=""))
        self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], []))

    def test_only_a_conflict_of_a_chain(self):
        for gh in (self.Finto(mergeable=True), self.Finto(mergeable=None), self.Finto(body="Nessuna issue."),
                   self.Finto(executor=None)):
            self.assertFalse(self.run_conflitto(gh))
            self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], []))

    def test_not_twice_while_the_machine_works(self):
        for stato in ("avviato", "in-coda"):
            gh = self.Finto(comments=[("Matleyx78", marker(stato, "ripresa", "codex"))])
            self.assertTrue(self.run_conflitto(gh))
            # A `pronta` that came meanwhile, from the CI of the commit in
            # conflict, goes away: the executor is about to change the branch.
            self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], ["/issues/7/labels/pronta"]))
        # A job sent and not started yet.
        gh = self.Finto(comments=[("Matleyx78", marker("concluso")),
                                  ("Matleyx78", f"**Mandato alla macchina**\n\n{macchina.MANDATO}")])
        self.assertTrue(self.run_conflitto(gh))
        self.assertEqual((self.sent, gh.written), ([], []))
        gh = self.Finto(labels=(), comments=[("Matleyx78", marker("avviato", "ripresa", "codex"))])
        self.assertTrue(self.run_conflitto(gh))
        self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], []))

    def test_waiting_for_a_ci_is_not_work(self):
        # 29/12/2026, #1336: in conflict from the merge of #1329 while it
        # waited for its CI; it went back to its executor 71 minutes later.
        gh = self.Finto(labels=(), comments=[("Matleyx78", marker("attesa-ci"))])
        self.assertTrue(self.run_conflitto(gh, passata=True))
        self.assertEqual(len(self.sent), 1)
        [text] = gh.written
        self.assertIn("ripresa automatica 1 di 3", text)
        self.assertIn("`pronta` arriva dopo la CI", text)
        self.assertEqual(gh.deleted, [])

    def test_not_twice_for_the_same_commit(self):
        # The CI of the commit in conflict ends green after the job is sent
        # and before it starts: the marker of the machine is newer than the
        # comment, and the chain no longer counts as sent.
        mine = f"**Conflitto con `main`**\n{macchina.MANDATO}\n{unisci.CONFLITTO}\n" \
               + unisci.TESTA.format(sha="b" * 40)
        comments = [("Matleyx78", marker("attesa-ci")), ("Matleyx78", mine), ("Matleyx78", marker("concluso"))]
        gh = self.Finto(comments=comments)
        self.assertEqual(macchina.stato(macchina.semplici(gh.raw), "Matleyx78"), "concluso")
        self.assertTrue(self.run_conflitto(gh, ora="2026-12-29T10:30:00Z"))
        self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], ["/issues/7/labels/pronta"]))
        # An hour later the job is lost: again, and it counts.
        self.assertTrue(self.run_conflitto(gh, ora="2026-12-29T11:30:00Z"))
        self.assertEqual(len(self.sent), 1)
        self.assertIn("ripresa automatica 2 di 3", gh.written[0])
        # The comment of another commit does not hold this one.
        other = mine.replace("b" * 40, "c" * 40)
        gh = self.Finto(comments=[("Matleyx78", other), ("Matleyx78", marker("concluso"))])
        self.assertTrue(self.run_conflitto(gh, ora="2026-12-29T10:30:00Z"))
        self.assertEqual(len(self.sent), 1)

    def test_the_round_only_when_the_chain_is_still(self):
        # Corrections asked and not started, a job interrupted, a pull
        # request the machine never worked on: not now.
        for comments in ([("Matleyx78", marker("concluso"))], [("Matleyx78", marker("interrotto"))], []):
            gh = self.Finto(labels=(), comments=comments)
            self.assertFalse(self.run_conflitto(gh, passata=True))
            self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], []))
        # Waiting for the merge: `pronta` is the last word of the machine.
        said = marker("concluso").replace("**Macchina**: x", "**Macchina**: CI verde su aaaaaaa: `pronta`")
        gh = self.Finto(comments=[("Matleyx78", said)])
        self.assertTrue(self.run_conflitto(gh, passata=True))
        self.assertEqual((len(self.sent), gh.deleted), (1, ["/issues/7/labels/pronta"]))

    def test_the_round_leaves_the_ones_of_the_owner(self):
        waiting = [("Matleyx78", marker("attesa-ci"))]
        for gh in (self.Finto(labels=("decisione",), comments=waiting),
                   self.Finto(labels=("pronta", "ferma"), comments=waiting),
                   self.Finto(labels=("avvia-da-chat",), comments=waiting),
                   self.Finto(draft=True, comments=waiting),
                   self.Finto(issue_labels=("decisione",), comments=waiting),
                   self.Finto(issue_labels=("agente:codex", "ferma"), comments=waiting)):
            self.assertFalse(self.run_conflitto(gh, passata=True))
            self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], []))
        # The merge itself still says it: there the owner asked for it.
        gh = self.Finto(issue_labels=("decisione",), comments=waiting)
        self.assertTrue(self.run_conflitto(gh))
        self.assertEqual(len(self.sent), 1)
        gh = self.Finto(issue_labels=("agente:codex", "pacchetto"), comments=waiting)
        self.assertTrue(self.run_conflitto(gh, passata=True))
        self.assertEqual(len(self.sent), 1)

    def test_the_owner_after_three_times(self):
        earlier = [("Matleyx78", f"x\n{unisci.CONFLITTO}")] * 3 + [("Matleyx78", marker("concluso"))]
        gh = self.Finto(comments=earlier)
        self.assertTrue(self.run_conflitto(gh))
        self.assertEqual(self.sent, [])
        [text] = gh.written
        self.assertIn("nella issue #10", text)
        self.assertIn("`codex Decisione del responsabile:", text)
        # The line to copy has no mention: one would start the agent at once.
        self.assertNotIn("@c", text)
        self.assertEqual((gh.labels, gh.deleted), (["decisione"], ["/issues/7/labels/pronta"]))

    def test_the_mark_of_somebody_else_does_not_count(self):
        earlier = [("estraneo", f"x\n{unisci.CONFLITTO}")] * 3 + [("Matleyx78", marker("concluso"))]
        gh = self.Finto(comments=earlier)
        self.assertTrue(self.run_conflitto(gh))
        self.assertEqual(len(self.sent), 1)
        self.assertIn("ripresa automatica 1 di 3", gh.written[0])

    def test_dry_run_writes_nothing(self):
        gh = self.Finto()
        self.assertTrue(self.run_conflitto(gh, dry_run=True))
        self.assertEqual((self.sent, gh.written, gh.deleted), ([], [], []))

    def test_the_automatic_merge_sends_it_too(self):
        gh = self.Finto()
        error = urllib.error.HTTPError("url", 422, "Unprocessable Entity", None, None)
        with mock.patch.dict(os.environ, {"MOTORE_CATENA": "locale"}), \
                mock.patch.object(macchina, "manda") as manda, \
                mock.patch.object(unisci, "unisci", side_effect=error):
            self.assertEqual(unisci.tratta(gh, 7, False, auto=True), 1)
        self.assertEqual(manda.call_count, 1)
        self.assertEqual(len(gh.written), 1)

    def test_a_job_that_does_not_leave_is_said_with_the_label(self):
        gh = self.Finto(labels=("pronta", "AAA-UNISCI"))
        error = urllib.error.HTTPError("url", 422, "Unprocessable Entity", None, None)
        with mock.patch.dict(os.environ, {"MOTORE_CATENA": "locale"}), \
                mock.patch.object(macchina, "manda", side_effect=macchina.Errore("no token")), \
                mock.patch.object(unisci, "unisci", side_effect=error):
            self.assertEqual(unisci.tratta(gh, 7, False), 1)
        # The words of before, and `pronta` stays.
        self.assertIn("conflitto con `main`", gh.written[0])
        self.assertNotIn(unisci.CONFLITTO, gh.written[0])
        self.assertEqual(gh.deleted, ["/issues/7/labels/AAA-UNISCI"])


class TuttiIConflitti(unittest.TestCase):
    """The conflicts do not wait for `pronta`: every run looks at every open
    pull request."""

    class Finto:
        repo, token = "Matleyx78/tecnigrafo", "tok"

        def __init__(self, pulls, broken=False):
            self.pulls, self.broken = pulls, broken

        def call(self, method, path, body=None):
            if self.broken:
                raise urllib.error.URLError("giù")
            if path.startswith("/pulls?"):
                return self.pulls
            return next(p for p in self.pulls if path == f"/pulls/{p['number']}")

    def run_conflitti(self, gh, motore="locale", fails=()):
        seen = []

        def conflitto(gh, number, dry_run, passata=False):
            seen.append((number, passata))
            if number in fails:
                raise macchina.Errore("no token")
            return True
        with mock.patch.dict(os.environ, {"MOTORE_CATENA": motore}), \
                mock.patch.object(unisci.time, "sleep") as sleep, mock.patch("sys.stderr"), \
                mock.patch.object(unisci, "conflitto", conflitto):
            unisci.conflitti(gh, False)
        return seen, sleep.call_count

    def test_every_open_pull_request(self):
        pulls = [{"number": 7, "mergeable": False}, {"number": 8, "mergeable": True, "draft": True},
                 {"number": 9, "mergeable": True}]
        self.assertEqual(self.run_conflitti(self.Finto(pulls)), ([(7, True), (9, True)], 0))
        # One that fails does not stop the others.
        self.assertEqual(self.run_conflitti(self.Finto(pulls), fails=(7,))[0], [(7, True), (9, True)])

    def test_github_is_given_time_after_a_merge(self):
        pulls = [{"number": 7, "mergeable": None}, {"number": 9, "mergeable": True}]
        self.assertEqual(self.run_conflitti(self.Finto(pulls)), ([(7, True), (9, True)], 1))

    def test_only_with_the_machine_and_never_an_error(self):
        pulls = [{"number": 7, "mergeable": False}]
        self.assertEqual(self.run_conflitti(self.Finto(pulls), motore="github")[0], [])
        self.assertEqual(self.run_conflitti(self.Finto(pulls, broken=True))[0], [])


class UltimaParola(unittest.TestCase):
    """The automatic merge takes a pull request of the machine only when the
    last word of the machine on it is `pronta`."""

    @staticmethod
    def detto(titolo, stato, quando):
        return {"user": {"login": "Matleyx78"}, "created_at": f"2026-12-29T10:{quando:02d}:00Z",
                "body": marker(stato).replace("**Macchina**: x", f"**Macchina**: {titolo}")}

    def test_the_words_of_the_machine(self):
        parola = lambda *raw: unisci.parola_della_macchina(list(raw), "Matleyx78")  # noqa: E731
        self.assertIsNone(parola())
        self.assertIsNone(parola({"user": {"login": "Matleyx78"}, "body": "Revisione di Claude",
                                  "created_at": "2026-12-29T10:00:00Z"}))
        for titolo in ("CI verde su 276c9b9, revisione giro 3 senza [bloccante]: `pronta`",
                       "CI verde su 656b5ec: `pronta`, senza revisione di un agente",
                       "revisione giro 1 senza [bloccante]: `pronta`"):
            self.assertEqual(parola(self.detto(titolo, "concluso", 1)), "pronta")
        # A CI awaited, an agent at work, corrections asked: not yet.
        attesa = self.detto("revisione giro 4 senza [bloccante]: `pronta` quando la CI di 844daaa è verde",
                            "attesa-ci", 2)
        self.assertEqual(parola(attesa), "altro")
        self.assertEqual(parola(self.detto("avvio ripresa (giro 0) con claude", "avviato", 2)), "altro")
        self.assertEqual(parola(self.detto("revisione giro 2: correzioni a codex", "concluso", 2)), "altro")
        # `pronta` first, then the machine went on: the label is old.
        prima = self.detto("CI verde su 844daaa, revisione giro 4 senza [bloccante]: `pronta`", "concluso", 1)
        self.assertEqual(parola(prima, self.detto("avvio ripresa (giro 0) con claude", "avviato", 3)), "altro")
        # The marker of somebody else is not the machine.
        estraneo = dict(self.detto("x: `pronta`", "concluso", 4), user={"login": "estraneo"})
        self.assertEqual(parola(self.detto("avvio revisione", "avviato", 2), estraneo), "altro")

    def test_the_automatic_merge_stops_there(self):
        asked = []

        class Finto:
            repo = "Matleyx78/tecnigrafo"

            def call(self, method, path, body=None):
                asked.append((method, path))
                return {"number": 7, "state": "open", "labels": [{"name": "pronta"}], "body": "Closes #10"}

            def grezzi(self, number):
                return [UltimaParola.detto("CI verde su aaaaaaa, revisione giro 2 senza [bloccante]: `pronta`",
                                           "concluso", 1),
                        UltimaParola.detto("avvio ripresa (giro 0) con codex", "avviato", 5)]

        with mock.patch("builtins.print"):
            self.assertEqual(unisci.unisci(Finto(), 7, False, auto=True), 0)
        self.assertEqual(asked, [("GET", "/pulls/7")])


class AllaPronta(unittest.TestCase):
    """docs/adr/0027: the label `pronta` runs the automatic
    merge of its pull request at once."""

    def run_main(self, argv, pull, queue=(), pulls=()):
        calls = []

        class Finto:
            def __init__(self, repo, token):
                pass

            def call(self, method, path, body=None):
                return list(pulls) if path.startswith("/pulls?") else pull

            def queue(self):
                return [q for q in queue if q[0] not in {c[0] for c in calls}]

        def tratta(gh, number, dry_run, auto=False, aspetta=False):
            calls.append((number, auto, aspetta))
            return 1
        self.rounds = []
        with mock.patch.dict(os.environ, {"GH_TOKEN": "tok"}), mock.patch.object(unisci, "GitHub", Finto), \
                mock.patch.object(unisci, "conflitti", lambda gh, dry: self.rounds.append(len(calls))), \
                mock.patch.object(unisci, "tratta", tratta):
            status = unisci.main(["unisci.py", *argv])
        return status, calls

    @staticmethod
    def pull(n, *labels, draft=False):
        return {"number": n, "draft": draft, "labels": [{"name": x} for x in labels]}

    def test_that_pull_request_waiting_for_its_checks_then_the_others(self):
        status, calls = self.run_main(
            ["--pronta", "7"], self.pull(7, "pronta"),
            queue=[(5, "2026-12-29T10:00:00Z", "Matleyx78")],
            pulls=[self.pull(7, "pronta"), self.pull(9, "pronta"), self.pull(8, "pronta", "ferma")])
        # Never red on the pull request, whatever happens to the merge.
        self.assertEqual(status, 0)
        self.assertEqual(calls, [(7, True, True), (5, False, False), (9, True, False)])
        # The conflicts: before anything else, and after every pull request.
        self.assertEqual(self.rounds, [0, 1, 2, 3])

    def test_not_the_ones_kept_out(self):
        for labels in (("pronta", "ferma"), ("pronta", "decisione"), ("pronta", "AAA-UNISCI"), ()):
            status, calls = self.run_main(["--pronta", "7"], self.pull(7, *labels))
            self.assertEqual((status, calls), (0, []))
        status, calls = self.run_main(["--pronta", "7"], self.pull(7, "pronta", draft=True))
        self.assertEqual(calls, [])

    def test_the_label_of_the_owner_as_before(self):
        status, calls = self.run_main(["7"], self.pull(7, "pronta", "AAA-UNISCI"),
                                      pulls=[self.pull(9, "pronta")])
        self.assertEqual((status, calls), (1, [(7, False, False)]))

    def test_usage(self):
        for argv in (["--pronta"], ["--pronta", "x"], ["--pronta", "7", "8"]):
            with mock.patch("sys.stderr"):
                self.assertEqual(unisci.main(["unisci.py", *argv]), 2)


if __name__ == "__main__":
    unittest.main()
