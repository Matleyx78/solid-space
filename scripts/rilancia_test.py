# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The solid-space authors
# Adapted from Tecnigrafo scripts/rilancia.py (pull request #1205)
#
# Tests of scripts/rilancia.py, without network: which CI runs start again
# because GitHub found no machine for a job (Tecnigrafo#1143, macOS).
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import rilancia  # noqa: E402


def job(id_, conclusion):
    return {"id": id_, "name": f"job {id_}", "conclusion": conclusion}


MACOS = 2


class DaRilanciare(unittest.TestCase):
    def test_only_jobs_without_a_machine(self):
        jobs = [job(1, "success"), job(MACOS, "cancelled"), job(3, "skipped")]
        self.assertTrue(rilancia.da_rilanciare(jobs, 1, lambda j: j["id"] == MACOS))

    def test_a_real_failure_is_left_alone(self):
        jobs = [job(1, "failure"), job(MACOS, "cancelled")]
        self.assertFalse(rilancia.da_rilanciare(jobs, 1, lambda j: j["id"] == MACOS))

    def test_cancelled_for_another_reason(self):
        # A run cancelled by a newer push: no annotation «not acquired».
        jobs = [job(1, "success"), job(MACOS, "cancelled")]
        self.assertFalse(rilancia.da_rilanciare(jobs, 1, lambda j: False))

    def test_at_most_two_new_attempts(self):
        jobs = [job(1, "success"), job(MACOS, "cancelled")]
        self.assertTrue(rilancia.da_rilanciare(jobs, 2, lambda j: True))
        self.assertFalse(rilancia.da_rilanciare(jobs, 3, lambda j: True))

    def test_green_run(self):
        self.assertFalse(rilancia.da_rilanciare([job(1, "success")], 1, lambda j: True))


if __name__ == "__main__":
    unittest.main()
