# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Tecnigrafo authors
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo commit a02fa2eac43af5a0aaccea28c22b68e9b3fabca3
#
# Tests of scripts/sentinella.py, without network: the choice of the stuck
# chains (docs/agenti/catena.md, "Sentinella"), with GitHub replaced by
# answers written here.
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

from __future__ import annotations

import contextlib
import datetime as dt
import io
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import sentinella  # noqa: E402

OWNER = "Matleyx78"


def stuck(it, soglia):
    return sentinella.stuck(it, soglia, OWNER)


def find(raw, now, soglia, gh):
    return sentinella.find(raw, now, soglia, gh, OWNER)


def comment(body: str, login: str = OWNER) -> dict:
    return {"login": login, "body": body, "created_at": "2026-11-14T18:30:00Z"}


def item(**kw) -> sentinella.Item:
    base = dict(number=7, is_pr=False, labels={"agente:codex"}, idle=90.0,
                comments=[comment("Presa in carico da Codex")])
    base.update(kw)
    return sentinella.Item(**base)


class Stuck(unittest.TestCase):
    def test_started_issue_without_movement_is_stuck(self):
        text = stuck(item(), 60)
        self.assertIsNotNone(text)
        self.assertIn("Catena ferma", text)
        self.assertIn("90 minuti", text)

    def test_threshold_and_upper_bound(self):
        self.assertIsNone(stuck(item(idle=59.0), 60))
        self.assertIsNotNone(stuck(item(idle=60.0), 60))
        self.assertIsNone(stuck(item(idle=24 * 60 + 1.0), 60))

    def test_not_started_is_left_alone(self):
        self.assertIsNone(stuck(item(comments=[comment("Una nota")]), 60))

    def test_issue_without_agent_label_is_left_alone(self):
        self.assertIsNone(stuck(item(labels={"idea"}), 60))

    def test_stop_labels(self):
        for label in ("pronta", "ferma", "proposta"):
            with self.subTest(label=label):
                self.assertIsNone(stuck(item(labels={"agente:claude", label}), 60))

    def test_issue_handled_by_open_pull_request(self):
        self.assertIsNone(stuck(item(handled_by_pr=True), 60))

    def test_pull_request_with_running_ci(self):
        pr = item(is_pr=True, labels={"AA-Presa in carico"})
        self.assertIsNotNone(stuck(pr, 60))
        pr.ci_running = True
        self.assertIsNone(stuck(pr, 60))

    def test_held_label_is_reported(self):
        text = stuck(item(labels={"agente:claude", "AA-Presa in carico"}), 60)
        self.assertIn("AA-Presa in carico", text)

    def test_decision_waiting_for_the_owner(self):
        it = item(labels={"agente:codex", "decisione"},
                  comments=[comment("Presa in carico da Codex"),
                            comment("Serve una decisione del responsabile: …")])
        self.assertIsNone(stuck(it, 60))

    def test_decision_written_and_not_picked_up(self):
        it = item(labels={"agente:codex", "decisione"},
                  comments=[comment("Presa in carico da Codex"),
                            comment("@codex Decisione del responsabile: A"),
                            comment("You have reached your usage limit", "chatgpt-codex-connector[bot]")])
        text = stuck(it, 60)
        self.assertIsNotNone(text)
        self.assertIn("Decisione non ripresa", text)

    def test_decision_with_another_stop_label(self):
        it = item(labels={"agente:codex", "decisione", "ferma"},
                  comments=[comment("@codex Decisione del responsabile: A")])
        self.assertIsNone(stuck(it, 60))

    def test_contributor_comment_is_not_a_decision(self):
        # A contributor writes a line that looks like a decision: only the
        # owner's comments count, so nothing is "not picked up".
        it = item(labels={"agente:codex", "decisione"},
                  comments=[comment("Presa in carico da Codex"),
                            comment("Serve una decisione del responsabile: …"),
                            comment("@codex Decisione del responsabile: A", "contributore")])
        self.assertIsNone(stuck(it, 60))

    def test_contributor_comment_does_not_hide_the_owner_decision(self):
        it = item(labels={"agente:codex", "decisione"},
                  comments=[comment("Presa in carico da Codex"),
                            comment("@codex Decisione del responsabile: A"),
                            comment("Grazie!", "contributore")])
        self.assertIn("Decisione non ripresa", stuck(it, 60))

    def test_contributor_mention_is_not_a_start(self):
        it = item(comments=[comment("@claude prova", "contributore")])
        self.assertIsNone(stuck(it, 60))

    def test_resume_written_by_avvia_and_not_picked_up(self):
        it = item(labels={"agente:claude", "decisione"},
                  comments=[comment("Presa in carico da Claude"),
                            comment("@claude [modello: opus] [impegno: medio] Leggi AGENTS.md …")])
        self.assertIn("Decisione non ripresa", stuck(it, 60))

    def test_agent_name_without_mention_is_not_a_start(self):
        it = item(labels={"agente:codex", "decisione"},
                  comments=[comment("Presa in carico da Codex"),
                            comment("codex Decisione del responsabile: A")])
        self.assertIsNone(stuck(it, 60))


NOW = dt.datetime(2026, 11, 14, 20, 0, tzinfo=dt.timezone.utc)


def raw(number: int, minutes_ago: int, labels=(), body: str = "", pr: bool = False,
        title: str = "") -> dict:
    updated = (NOW - dt.timedelta(minutes=minutes_ago)).strftime("%Y-%m-%dT%H:%M:%SZ")
    r = {"number": number, "updated_at": updated, "body": body, "title": title,
         "labels": [{"name": n} for n in labels]}
    if pr:
        r["pull_request"] = {}
    return r


class FakeGitHub:
    def __init__(self, comments: dict[int, list[dict]], running=(), green=()):
        self._comments, self._running, self._green = comments, set(running), set(green)

    def ci_running(self, number: int) -> bool:
        return number in self._running

    def ci_green(self, number: int) -> bool:
        return number in self._green

    def comments(self, number: int) -> list[dict]:
        return list(self._comments.get(number, []))


def handover(number: int, at: str) -> dict:
    c = comment(f"@codex Prima di tutto esegui git fetch origin. Sei il revisore della pull request #{number} …")
    c["created_at"] = at
    return c


class Find(unittest.TestCase):
    def test_handover_in_the_issue_without_answer(self):
        # Claude opened PR 20, the CI passed, the hand-over to Codex went to
        # issue 10, and Codex never took it (quota).
        items = [raw(10, 90, {"agente:claude"}),
                 raw(20, 95, {}, "Closes #10", pr=True)]
        gh = FakeGitHub({10: [comment("Presa in carico da Claude"),
                              handover(20, "2026-11-14T18:30:00Z")]})
        found = find(items, NOW, 60, gh)
        self.assertEqual([it.number for it, _, _ in found], [20])
        self.assertIn("90 minuti", found[0][1])

    def test_handover_linked_by_the_start_line(self):
        items = [raw(10, 90, {"agente:codex"}),
                 raw(20, 95, {}, "Revisione della correzione: da fare\n\nAvvia dopo il merge: #10", pr=True)]
        gh = FakeGitHub({10: [handover(20, "2026-11-14T18:30:00Z")]})
        self.assertEqual([it.number for it, _, _ in find(items, NOW, 60, gh)], [20])

    def test_recent_movement_in_the_issue_keeps_the_chain_alive(self):
        items = [raw(10, 10, {"agente:claude"}),
                 raw(20, 95, {}, "Closes #10", pr=True)]
        gh = FakeGitHub({10: [handover(20, "2026-11-14T19:50:00Z")]})
        self.assertEqual(find(items, NOW, 60, gh), [])

    def test_running_ci_keeps_the_chain_alive(self):
        items = [raw(10, 90, {"agente:claude"}),
                 raw(20, 95, {}, "Closes #10", pr=True)]
        gh = FakeGitHub({10: [handover(20, "2026-11-14T18:30:00Z")]}, running={20})
        self.assertEqual(find(items, NOW, 60, gh), [])

    def test_quoted_start_line_does_not_link(self):
        items = [raw(10, 90, {"agente:claude"}),
                 raw(20, 95, {}, "Abbiamo tolto la riga Avvia dopo il merge: #10", pr=True)]
        gh = FakeGitHub({10: [comment("Presa in carico da Claude")]})
        self.assertEqual([it.number for it, _, _ in find(items, NOW, 60, gh)], [10])


class MissingHandOver(unittest.TestCase):
    """The sentinel makes the hand-over itself when it is certain
    (docs/DECISIONI.md, 2026-11-28, Catena 2)."""

    def run_find(self, title="[0.4-P3] feat: x", issue_labels=("agente:claude", "pacchetto"),
                 pr_labels=(), body="Closes #10", green=True, pr_comments=(),
                 issue_comments=None):
        items = [raw(10, 90, issue_labels),
                 raw(20, 95, pr_labels, body, pr=True, title=title)]
        if issue_comments is None:
            issue_comments = [comment("Presa in carico da Claude")]
        gh = FakeGitHub({10: list(issue_comments), 20: list(pr_comments)},
                        green={20} if green else ())
        found = find(items, NOW, 60, gh)
        self.assertEqual([it.number for it, _, _ in found], [20])
        return found[0][1], found[0][2]

    def test_work_package_of_claude_goes_to_codex(self):
        text, step = self.run_find()
        self.assertEqual(step, ("revisione", "codex"))
        self.assertIn("Passaggio mancante", text)
        self.assertIn("giro di revisione 1", text)

    def test_work_package_of_codex_goes_to_claude(self):
        _, step = self.run_find(issue_labels=("agente:codex", "pacchetto"),
                                issue_comments=[comment("Presa in carico da Codex")])
        self.assertEqual(step, ("revisione", "claude"))

    def test_second_claude_session_counts_as_claude(self):
        _, step = self.run_find(issue_labels=("agente:claude-2",), title="[0.3-FS2] perf: y")
        self.assertEqual(step, ("revisione", "codex"))

    def test_contract_correction(self):
        _, step = self.run_find(title="fix(geom2d): contract", issue_labels=("agente:codex", "contratto"),
                                body="Revisione del contratto: da fare\n\nCloses #10\nAvvia dopo il merge: #11",
                                issue_comments=[comment("Presa in carico da Codex")])
        self.assertEqual(step, ("revisione", "claude"))

    def test_references_get_pronta(self):
        text, step = self.run_find(title="[0.4-R2] test: cases", issue_labels=("agente:codex", "riferimenti"),
                                   issue_comments=[comment("Presa in carico da Codex")])
        self.assertEqual(step, ("pronta", None))
        self.assertIn("`pronta`", text)

    def test_red_or_unknown_ci_is_ferma(self):
        text, step = self.run_find(green=False)
        self.assertIsNone(step)
        self.assertIn("Catena ferma", text)

    def test_held_label_is_ferma(self):
        _, step = self.run_find(pr_labels=("AA-Presa in carico",))
        self.assertIsNone(step)

    def test_after_a_review_is_ferma(self):
        _, step = self.run_find(pr_comments=[comment("Revisione di Codex\n\nGiro di revisione: 1")])
        self.assertIsNone(step)

    def test_hand_over_already_written_is_ferma(self):
        _, step = self.run_find(issue_comments=[comment("Presa in carico da Claude"),
                                                handover(20, "2026-11-14T18:30:00Z")
                                                | {"body": "@codex Prima di tutto esegui git fetch origin. "
                                                   "Leggi AGENTS.md e seguilo alla lettera. Rivedi la pull "
                                                   "request #20 come dice docs/agenti/catena.md in "
                                                   "\"Revisione (revisore)\" (giro 1)."}])
        self.assertIsNone(step)

    def test_closing_of_the_stage_is_ferma(self):
        _, step = self.run_find(title="docs: chiusura della tappa 0.4", issue_labels=("agente:codex",),
                                issue_comments=[comment("Presa in carico da Codex")])
        self.assertIsNone(step)

    def test_unknown_executor_is_ferma(self):
        _, step = self.run_find(issue_labels=("pacchetto",))
        self.assertIsNone(step)


class Titoli(unittest.TestCase):
    """The titles of solid-space, with and without the S of the first stages."""

    def test_titles(self):
        for title in ("[0.5-RS2] Casi", "[0.5-RS15a] Casi", "[0.2-R3] Casi"):
            self.assertTrue(sentinella.REFERENCES_TITLE.search(title), title)
            self.assertFalse(sentinella.WORK_TITLE.search(title), title)
        for title in ("[0.5-PS2] fix", "[0.4-PS12a] fix", "[0.2-P3] fix", "[FS1] fix", "[0.5-CS] Decisioni",
                      "[0.3-C] Decisioni"):
            self.assertTrue(sentinella.WORK_TITLE.search(title), title)
            self.assertFalse(sentinella.REFERENCES_TITLE.search(title), title)
        for title in ("docs: piano della 0.5", "[0.8.3-PT2] altro repository"):
            self.assertFalse(sentinella.WORK_TITLE.search(title) or sentinella.REFERENCES_TITLE.search(title))


class Controlli(unittest.TestCase):
    def test_merge_job_and_old_duplicates_do_not_count(self):
        runs = [{"id": 1, "name": "CI", "status": "completed", "conclusion": "cancelled"},
                {"id": 2, "name": "CI", "status": "completed", "conclusion": "success"},
                {"id": 3, "name": "unisci", "status": "in_progress", "conclusion": None}]
        self.assertEqual([r["id"] for r in sentinella.controlli(runs)], [2])


class DaChat(unittest.TestCase):
    # Tecnigrafo#1143, strada B: after «Lavoro non completato» the owner
    # starts the executor from the chat, with the model and effort he chooses.

    def c(self, body, when="2026-12-12T10:00:00Z"):
        return {"login": "Matleyx78", "body": body, "created_at": when}

    def test_last_comment_decides(self):
        self.assertTrue(sentinella.incompleto([self.c("Giro di revisione: 2"),
                                               self.c("**Lavoro non completato**: restano 2")]))
        self.assertFalse(sentinella.incompleto([self.c("Lavoro non completato"),
                                                self.c("Revisione di Claude")]))
        self.assertFalse(sentinella.incompleto([]))

    def test_round_and_message(self):
        self.assertEqual(sentinella.giro([self.c("Giro di revisione: 1"),
                                          self.c("Giro di revisione: 2")]), 2)
        text = sentinella.messaggio_chat("Matleyx78/solid-space", 456, "feat/ps15", "claude", 2)
        self.assertNotIn("@", text)
        self.assertIn("scripts/passa.sh claude 456 revisione 3", text)

    def test_executor(self):
        self.assertEqual(sentinella.executor_of({"agente:claude-2", "pacchetto"}), "claude")
        self.assertEqual(sentinella.executor_of({"agente:codex"}), "codex")
        self.assertIsNone(sentinella.executor_of({"agente:codex", "agente:claude"}))
        self.assertIn("avvia-da-chat", sentinella.STOP_LABELS)


def macchina_dice(stato: str, quando: str = "2026-11-14T18:30:00Z") -> dict:
    return {"login": OWNER, "created_at": quando, "body": (
        "**Macchina**: passo\n\n<!-- catena v1: id=7-esecuzione-g0 catena=a/b#7 pr=- "
        f"ruolo=esecuzione giro=0 agente=codex esecutore=codex sha=- stato={stato} tentativo=1 -->")}


class ConLaMacchina(unittest.TestCase):
    """MOTORE_CATENA=locale (docs/adr/0027)."""

    def ferma(self, idle: float, *comments: dict, **kw) -> str | None:
        return sentinella.stuck(item(idle=idle, comments=list(comments), **kw), 60, OWNER, True)

    def test_times_by_state(self):
        for stato, minuti in (("avviato", 180), ("attesa-ci", 120), ("in-coda", 1440),
                              ("concluso", 1440), ("interrotto", 60)):
            with self.subTest(stato=stato):
                self.assertIsNone(self.ferma(minuti - 1, macchina_dice(stato)))
                text = self.ferma(minuti, macchina_dice(stato))
                self.assertIn("Catena ferma", text)
                self.assertIn("/riavvia", text)
        # Older than a day still counts, or 24 hours would never be seen.
        self.assertIsNotNone(self.ferma(48 * 60, macchina_dice("in-coda")))
        self.assertIsNone(self.ferma(48 * 60 + 1, macchina_dice("in-coda")))

    def test_job_sent_and_not_started(self):
        sent = comment(sentinella.macchina.MANDATO)
        self.assertIsNone(self.ferma(600, sent))
        self.assertIsNotNone(self.ferma(1440, sent))

    def test_chain_of_the_chat_keeps_the_threshold(self):
        self.assertIsNotNone(self.ferma(60, comment("Presa in carico da Claude")))
        self.assertIsNone(self.ferma(600, comment("Una nota")))

    def test_mention_that_starts_nobody(self):
        # scripts/passa.sh that could not read MOTORE_CATENA.
        mention = comment("@claude Leggi AGENTS.md")
        self.assertIsNotNone(self.ferma(60, macchina_dice("avviato", "2026-11-14T18:00:00Z"), mention))

    def test_decision(self):
        labels = {"agente:codex", "decisione"}
        decision = comment("@codex Decisione del responsabile: sì")
        sent = {"login": "github-actions[bot]", "body": sentinella.macchina.MANDATO,
                "created_at": "2026-11-14T18:30:09Z"}
        text = self.ferma(60, decision, labels=labels)      # decisione.yml did not run
        self.assertIn("Decisione non ripresa", text)
        self.assertIn("scrivi di nuovo la decisione", text)
        self.assertIsNone(self.ferma(600, decision, sent, labels=labels))
        self.assertIsNotNone(self.ferma(1440, decision, sent, labels=labels))
        self.assertIsNone(self.ferma(1440, macchina_dice("interrotto"), labels=labels))

    def test_the_machine_changes_nothing_on_github(self):
        self.assertIsNone(stuck(item(comments=[macchina_dice("avviato")]), 60))
        self.assertIsNone(stuck(item(idle=1500.0), 60))


class MacchinaFerma(unittest.TestCase):
    def passo(self, accesi, aperte=(), dry_run=False) -> list[tuple[str, str]]:
        calls = []

        class Gh:
            def call(self, method, path, body=None):
                calls.append((method, path))

        raw = [{"number": n, "title": sentinella.FERMA_TITOLO} for n in aperte]
        raw.append({"number": 1, "title": "altro"})
        with contextlib.redirect_stdout(io.StringIO()):
            sentinella.controlla_macchina(Gh(), raw, accesi, dry_run)
        return calls

    def test_opens_and_closes_the_issue(self):
        self.assertEqual(self.passo([]), [("POST", "/issues")])
        self.assertEqual(self.passo([], aperte=[9]), [])
        self.assertEqual(self.passo(["m1"]), [])
        self.assertEqual(self.passo(["m1"], aperte=[9]),
                         [("POST", "/issues/9/comments"), ("PATCH", "/issues/9")])

    def test_unknown_is_not_off(self):
        self.assertEqual(self.passo(None), [])
        self.assertEqual(self.passo([], dry_run=True), [])


if __name__ == "__main__":
    unittest.main()
