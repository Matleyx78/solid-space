# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit 62575a3de45fd82d7fa7694a0232ae4a4158efcf
#
# Tests of scripts/linee.py, without network: the issue of the lines of work
# and the precedence of an issue (docs/LAVORO-IN-PARALLELO.md, "Le linee").
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import linee  # noqa: E402
from linee import Linea  # noqa: E402

BODY = """Testo di spiegazione, con L1 dentro una frase.

- [x] L2 · solid-space · retini curvi (0.5)
- [X] L1 · tecnigrafo · DWG (0.8.3, 0.8.4)
- [ ] L3 · tecnigrafo · comandi mancanti
- [x] L6 · libera

```
- [x] L9 · un esempio
```
"""


def issue(number: int, login: str = "Matleyx78", body: str = BODY, **more) -> dict:
    return {"number": number, "body": body, "user": {"login": login}, **more}


class Leggi(unittest.TestCase):
    def test_order_and_state(self):
        self.assertEqual(linee.leggi(BODY), [
            Linea("L2", True, "solid-space"), Linea("L1", True, "tecnigrafo"),
            Linea("L3", False, "tecnigrafo"), Linea("L6", True, "libera")])

    def test_forms_of_a_row(self):
        for row in ("- [x] L1 · tecnigrafo", "* [x] **L1** · Tecnigrafo · DWG",
                    "- [x] L1: tecnigrafo (0.8.3)", "- [x] L1 — tecnigrafo — DWG",
                    "- [x] L1 tecnigrafo DWG"):
            with self.subTest(row=row):
                self.assertEqual(linee.leggi(row), [Linea("L1", True, "tecnigrafo")])

    def test_what_cannot_be_read_is_an_error(self):
        for body, message in (("", "no line"), ("- [x] L7 · tecnigrafo", "L1 to L6"),
                              ("- [x] L1 · tecnigraffo · DWG", "is not one of"),
                              ("- [x] L1", "not understood"), ("- [x] DWG", "not understood"),
                              ("- [v] L1 · tecnigrafo", "not understood"),
                              ("- [x] L1 · tecnigrafo\n- [ ] L1 · solid-space", "twice")):
            with self.subTest(body=body), self.assertRaisesRegex(linee.Errore, message):
                linee.leggi(body)


class Posto(unittest.TestCase):
    def setUp(self):
        self.linee = linee.leggi(BODY)

    def posto(self, *labels, repo="tecnigrafo"):
        return linee.posto({"agente:claude", *labels}, self.linee, repo)

    def test_precedence_is_the_order(self):
        self.assertEqual(self.posto("L1"), 1)
        self.assertEqual(self.posto("L2", repo="solid-space"), 0)

    def test_off_other_repository_free_or_missing(self):
        for label in ("L3", "L2", "L6", "L5"):
            with self.subTest(label=label):
                self.assertIsNone(self.posto(label))

    def test_without_a_line_after_all(self):
        self.assertEqual(self.posto(), 4)

    def test_two_lines_one_on(self):
        self.assertEqual(self.posto("L1", "L3"), 1)


class Carica(unittest.TestCase):
    def carica(self, *issues):
        paths = []

        def call(path, token):
            paths.append(path)
            return list(issues)

        out = linee.carica(call, "token")
        self.assertEqual(paths, ["repos/Matleyx78/tecnigrafo/issues"
                                 "?labels=linee&state=open&per_page=100"])
        return out

    def test_no_issue_no_lines(self):
        self.assertIsNone(self.carica())

    def test_only_the_owner_and_no_pull_requests(self):
        self.assertIsNone(self.carica(issue(1, "someone"), issue(2, pull_request={})))
        self.assertEqual(len(self.carica(issue(1, "someone"), issue(3))), 4)

    def test_two_issues_or_a_wrong_one(self):
        with self.assertRaisesRegex(linee.Errore, "#3, #4"):
            self.carica(issue(3), issue(4))
        with self.assertRaisesRegex(linee.Errore, "tecnigrafo#3: no line"):
            self.carica(issue(3, body="niente"))


if __name__ == "__main__":
    unittest.main()
