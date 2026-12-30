# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo scripts/liberati_test.py (pull request #1205)
#
# Tests of scripts/liberati.py, without network: which open issues a merge
# frees and how many start within the limit of open chains
# (docs/agenti/catena.md, "Dopo il merge").
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

from __future__ import annotations

import contextlib
import io
import json
import os
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import liberati  # noqa: E402


def issue(number: int, body: str = "", labels=("agente:codex",)) -> dict:
    return {"number": number, "body": body, "labels": [{"name": n} for n in labels]}


def pr(number: int, body: str = "", labels=()) -> dict:
    r = issue(number, body, labels)
    r["pull_request"] = {}
    return r


class Dipendenze(unittest.TestCase):
    def test_lines_and_other_repositories(self):
        body = ("**Dipende da:** #3, #4 e Matleyx78/solid-space#40\n"
                "**Riferimenti:** #5\n"
                "Testo che cita #6\n"
                "```\n**Dipende da:** #7\n```\n")
        self.assertEqual(liberati.dipendenze(body), [3, 4, 5])


class Candidati(unittest.TestCase):
    def test_freed_only_when_every_dependency_is_closed(self):
        aperte = [issue(10, "**Riferimenti:** #5"),
                  issue(11, "**Dipende da:** #5, #6"),
                  issue(6, "", labels=("agente:claude", "AA-Presa in carico")),
                  issue(12, "**Dipende da:** #4")]
        self.assertEqual(liberati.candidati(aperte, {5}), [10])

    def test_needs_an_agent_and_no_held_label(self):
        aperte = [issue(10, "**Dipende da:** #5", labels=("idea",)),
                  issue(11, "**Dipende da:** #5", labels=("agente:claude", "AA-Presa in carico")),
                  issue(12, "**Dipende da:** #5", labels=("agente:claude",))]
        self.assertEqual(liberati.candidati(aperte, {5}), [12])

    def test_pull_requests_are_not_candidates(self):
        self.assertEqual(liberati.candidati([pr(10, "**Dipende da:** #5")], {5}), [])


class Scegli(unittest.TestCase):
    def test_limit_of_open_chains(self):
        aperte = ([issue(n, "**Dipende da:** #5") for n in (10, 11, 12)]
                  + [pr(n) for n in range(20, 25)]          # five open, not ready
                  + [pr(30, labels=("pronta",))])            # ready: not counted
        out = liberati.scegli(aperte, {5}, gia=[40], avviata=lambda n: False, limite=8)
        # 8 - 5 open pull requests - 1 started by its line = 2 places.
        self.assertEqual(out, {"avvia": [10, 11], "oltre": [12]})

    def test_started_or_named_issues_are_left_alone(self):
        aperte = [issue(10, "**Dipende da:** #5"), issue(11, "**Dipende da:** #5"),
                  issue(12, "**Dipende da:** #5"), pr(20, "Closes #11")]
        out = liberati.scegli(aperte, {5}, gia=[12], avviata=lambda n: n == 10, limite=8)
        self.assertEqual(out, {"avvia": [], "oltre": []})

    def test_line_of_an_issue_that_still_waits_takes_no_place(self):
        # The merge of #1276: #1222, in its line «Avvia dopo il merge», waited
        # for #1221 and did not start, but took one of the two places.
        aperte = [issue(1221, labels=("agente:claude",)),
                  issue(1222, "**Dipende da:** #1221, #1220", labels=("agente:claude",)),
                  issue(1223, "**Dipende da:** #1220"), issue(1225, "**Dipende da:** #1220"),
                  issue(1227, "**Dipende da:** #1220"), pr(1278, "Closes #1221")]
        out = liberati.scegli(aperte, {1220}, gia=[1222], avviata=lambda n: False, limite=3)
        self.assertEqual(out, {"avvia": [1223, 1225], "oltre": [1227]})

    def test_line_of_an_issue_that_started_takes_a_place(self):
        aperte = [issue(n, "**Dipende da:** #5") for n in (10, 11, 12)]
        out = liberati.scegli(aperte, {5}, gia=[10], avviata=lambda n: False, limite=2)
        self.assertEqual(out, {"avvia": [11], "oltre": [12]})

    def test_line_of_an_issue_that_waits_for_another_repository(self):
        aperte = [issue(10, "**Dipende da:** #5"),
                  issue(11, "**Dipende da:** #5 e Matleyx78/solid-space#385")]
        out = liberati.scegli(aperte, {5}, gia=[11], avviata=lambda n: False, limite=1,
                              pronta=lambda n: n != 11)
        self.assertEqual(out, {"avvia": [10], "oltre": []})

    def test_held_issue_without_pull_request_counts(self):
        aperte = [issue(10, "**Dipende da:** #5"),
                  issue(11, labels=("agente:claude", "AA-Presa in carico"))]
        self.assertEqual(liberati.catene_aperte(aperte), 1)
        self.assertEqual(liberati.scegli(aperte, {5}, [], lambda n: False, limite=1),
                         {"avvia": [], "oltre": [10]})


def in_tappa(number, body="", labels=("agente:codex",), state="open"):
    r = issue(number, body, labels)
    r["milestone"] = {"title": "v0.8.3", "state": state}
    return r


class Tutte(unittest.TestCase):
    # --tutte, every hour and at the opening of a stage (Tecnigrafo#1197, pistes 4 and
    # 10).

    def test_free_issues_of_an_open_milestone(self):
        aperte = [in_tappa(10, "**Dipende da:** Matleyx78/solid-space#385"),
                  in_tappa(11),
                  in_tappa(12, "**Dipende da:** #11"),
                  in_tappa(13, state="closed"),
                  issue(14),                                   # no milestone
                  in_tappa(15, labels=("agente:claude", "decisione")),
                  in_tappa(16, labels=("agente:claude", "avvia-da-chat")),
                  in_tappa(17, labels=("idea",))]
        self.assertEqual(liberati.tutte_libere(aperte), [10, 11])

    def test_other_repositories_must_be_closed(self):
        self.assertEqual(liberati.esterne("**Dipende da:** #3 e Matleyx78/solid-space#385\n"),
                         [("Matleyx78/solid-space", 385)])
        aperte = [in_tappa(10, "**Dipende da:** Matleyx78/solid-space#385"), in_tappa(11)]
        out = liberati.scegli(aperte, None, [], lambda n: False, 8, pronta=lambda n: n != 10)
        self.assertEqual(out, {"avvia": [11], "oltre": []})

    def test_started_issues_are_not_started_again(self):
        aperte = [in_tappa(10), in_tappa(11), pr(20, "Closes #11")]
        out = liberati.scegli(aperte, None, [], lambda n: n == 10, 8)
        self.assertEqual(out, {"avvia": [], "oltre": []})


class Linee(unittest.TestCase):
    """The places with the lines of work (scripts/linee.py)."""

    # 10 and 13 of the first line, 11 of the second, 12 of a line off, 14 without.
    POSTI = {10: 0, 13: 0, 11: 1, 12: None, 14: 6}

    def test_places_in_the_order_of_the_lines(self):
        aperte = [in_tappa(n) for n in (11, 12, 13, 14, 10)]
        out = liberati.scegli(aperte, None, [], lambda n: False, 3, posto=self.POSTI.get)
        self.assertEqual(out, {"avvia": [10, 13, 11], "oltre": [14], "spente": [12]})

    def test_places_left_by_the_first_line_go_to_the_others(self):
        aperte = [in_tappa(n) for n in (10, 11, 14)]
        out = liberati.scegli(aperte, None, [], lambda n: False, 3, posto=self.POSTI.get)
        self.assertEqual(out, {"avvia": [10, 11, 14], "oltre": [], "spente": []})

    def test_a_freed_issue_does_not_pass_before_a_line_with_precedence(self):
        # The merge frees 11, of the second line; 10, of the first, was free.
        aperte = [in_tappa(10), in_tappa(11, "**Dipende da:** #5"),
                  in_tappa(12, "**Dipende da:** #5")]
        out = liberati.scegli(aperte, {5}, [], lambda n: False, 1, posto=self.POSTI.get)
        self.assertEqual(out, {"avvia": [], "oltre": [11], "spente": [12]})
        out = liberati.scegli(aperte, {5}, [], lambda n: False, 2, posto=self.POSTI.get)
        self.assertEqual(out, {"avvia": [11], "oltre": [], "spente": [12]})

    def test_open_chains_of_a_line_off_keep_their_place(self):
        aperte = [in_tappa(10), in_tappa(11), pr(20, "Closes #12"), in_tappa(12)]
        out = liberati.scegli(aperte, None, [], lambda n: False, 2, posto=self.POSTI.get)
        self.assertEqual(out, {"avvia": [10], "oltre": [11], "spente": []})

    def test_lines_avvia_dopo_il_merge(self):
        # Off and never started: it waits. Off but already started: it goes on.
        self.assertEqual(liberati.ammesse([10, 12], lambda n: False, self.POSTI.get), [10])
        self.assertEqual(liberati.ammesse([10, 12], lambda n: n == 12, self.POSTI.get), [10, 12])
        self.assertEqual(liberati.ammesse([10, 12], lambda n: False), [10, 12])


class AllaMacchina(unittest.TestCase):
    """The chains of the machine (docs/adr/0027) that no label shows yet."""

    def conta(self, aperte, stati, gia=()):
        return liberati.alla_macchina(aperte, list(gia), stati.get)

    def test_job_sent_or_not_over(self):
        aperte = [issue(n) for n in range(10, 17)]
        stati = {10: "mandato", 11: "in-coda", 12: "avviato", 13: "attesa-ci", 14: "concluso",
                 15: "interrotto", 16: None}
        self.assertEqual(self.conta(aperte, stati), 4)

    def test_counted_only_once(self):
        # Held, named by a pull request, started just now: counted elsewhere.
        aperte = [issue(10, labels=("agente:codex", "AA-Presa in carico")), issue(11), issue(12),
                  pr(20, "Closes #11")]
        stati = {n: "avviato" for n in (10, 11, 12)}
        self.assertEqual(self.conta(aperte, stati, gia=[12]), 0)

    def test_waiting_for_the_owner_or_no_agent(self):
        aperte = [issue(10 + i, labels=labels) for i, labels in enumerate((
            ("agente:codex", "ferma"), ("agente:codex", "decisione"), ("agente:codex", "pronta"),
            ("idea",)))]
        self.assertEqual(self.conta(aperte, {n: "avviato" for n in range(10, 14)}), 0)

    def test_stopped_to_wait_for_another_issue(self):
        # The job ended in a pull request already merged: the issue still says
        # "avviato", but nobody works on it until #30 is closed.
        aperte = [issue(10, "**Dipende da:** #30"), issue(30, labels=("idea",))]
        self.assertEqual(self.conta(aperte, {10: "avviato"}), 0)
        self.assertEqual(self.conta(aperte[:1], {10: "avviato"}), 1)

    def test_stopped_to_wait_for_another_repository(self):
        aperte = [issue(10, "**Dipende da:** Matleyx78/solid-space#7")]
        for pronta, attese in ((False, 0), (True, 1)):
            self.assertEqual(liberati.alla_macchina(
                aperte, [], {10: "avviato"}.get, lambda n, p=pronta: p), attese)

    def test_a_job_on_its_way_counts_even_if_the_issue_waits(self):
        aperte = [issue(10, "**Dipende da:** #30"), issue(11, "**Dipende da:** #30"),
                  issue(30, labels=("idea",))]
        self.assertEqual(self.conta(aperte, {10: "mandato", 11: "in-coda"}), 2)

    def test_they_take_a_place(self):
        aperte = [issue(n, "**Dipende da:** #5") for n in (10, 11, 12, 13)]
        out = liberati.scegli(aperte, {5}, [], lambda n: n == 10, 3, altre=1)
        self.assertEqual(out, {"avvia": [11, 12], "oltre": [13]})


class PrimiAvvii(unittest.TestCase):
    """docs/adr/0027: with the machine, and until Tecnigrafo shares the
    places, no issue starts here for the first time by itself."""

    LINEE = "- [x] L2 · solid-space · retini\n- [ ] L4 · solid-space · base 3D\n"

    def run_main(self, *argv, motore="locale", comuni=False, commenti=None, aperte=None,
                 linee=LINEE):
        aperte = aperte if aperte is not None else [in_tappa(10), in_tappa(11), in_tappa(12)]
        calls = []

        def call(path, token):
            calls.append(path)
            if path.startswith("repos/Matleyx78/tecnigrafo/issues?labels=linee"):
                return [{"number": 1347, "user": {"login": "Matleyx78"}, "body": linee}]
            if "/comments" in path:
                n = int(path.split("/issues/")[1].split("/")[0])
                return [{"user": {"login": "Matleyx78"}, "body": b,
                         "created_at": "2026-12-30T08:00:00Z"} for b in (commenti or {}).get(n, [])]
            if "/issues?state=open" in path:
                return aperte
            if "/pulls/" in path:
                return {"body": "Closes #5"}
            return {"state": "closed"}

        env = {"GITHUB_REPOSITORY": "Matleyx78/solid-space", "GH_TOKEN": "x",
               "MOTORE_CATENA": motore, "LIMITE": "2"}
        out, err = io.StringIO(), io.StringIO()
        with mock.patch.dict(os.environ, env), mock.patch.object(liberati, "call", call), \
                mock.patch.object(liberati, "POSTI_IN_COMUNE", comuni), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = liberati.main(["liberati.py", *argv])
        self.calls, self.err = calls, err.getvalue()
        return code, out.getvalue()

    def test_held_with_the_machine(self):
        code, out = self.run_main("--tutte")
        self.assertEqual((code, json.loads(out)),
                         (0, {"avvia": [], "oltre": [], "spente": [], "trattenute": [10, 11, 12]}))

    def test_held_after_a_merge(self):
        aperte = [in_tappa(10, "**Dipende da:** #5"), in_tappa(11)]
        code, out = self.run_main("33", aperte=aperte)
        self.assertEqual((code, json.loads(out)["trattenute"]), (0, [10]))

    def test_without_the_machine_as_before(self):
        # The lines are not even read: today they are a reminder here.
        for motore in ("github", ""):
            code, out = self.run_main("--tutte", motore=motore, linee="- [ ] broken")
            self.assertEqual((code, json.loads(out)), (0, {"avvia": [10, 11], "oltre": [12]}))
            self.assertFalse([c for c in self.calls if "labels=linee" in c])
        code, out = self.run_main("--ammesse", "10", "11", motore="github")
        self.assertEqual((code, out.split(), self.err), (0, ["10", "11"], ""))

    def test_a_chain_already_started_goes_on(self):
        started = {11: ["Presa in carico da Codex"], 12: [liberati.macchina.MANDATO]}
        code, out = self.run_main("--ammesse", "10", "11", "12", commenti=started)
        self.assertEqual((code, out.split()), (0, ["11", "12"]))
        self.assertIn("#10", self.err)

    def test_when_the_places_are_shared(self):
        code, out = self.run_main("--tutte", comuni=True)
        self.assertEqual((code, json.loads(out)), (0, {"avvia": [10, 11], "oltre": [12], "spente": []}))
        code, out = self.run_main("--ammesse", "10", comuni=True)
        self.assertEqual(out.split(), ["10"])


if __name__ == "__main__":
    unittest.main()
