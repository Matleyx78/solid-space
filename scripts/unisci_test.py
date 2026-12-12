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

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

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


if __name__ == "__main__":
    unittest.main()
