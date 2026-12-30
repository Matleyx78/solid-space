#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The solid-space authors
#
# Tests of scripts/controlla.sh: how many jobs the build and the tests run
# (docs/adr/0027). No compiler: cmake, ctest, nproc and getconf are stand-ins.
#
#     python3 -m unittest discover -s scripts -p '*_test.py'

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NPROC = "echo ${OMP_NUM_THREADS:-12}"  # as the one of coreutils, on 12 processors


class Processi(unittest.TestCase):
    def jobs(self, step: str, nproc: str = NPROC, **env: str) -> str:
        """The arguments of cmake or ctest in `step`, without the folder."""
        with tempfile.TemporaryDirectory() as tmp:
            seen = Path(tmp) / "seen"
            for name, body in (("cmake", f'echo "$*" > "{seen}"'), ("ctest", f'echo "$*" > "{seen}"'),
                               ("nproc", nproc), ("getconf", "echo 14")):
                tool = Path(tmp) / name
                tool.write_text(f"#!/bin/sh\n{body}\n", encoding="utf-8")
                tool.chmod(0o755)
            clean = {k: v for k, v in os.environ.items()
                     if k not in ("SS_JOBS", "SS_PRESET", "SS_BUILD_SUFFIX", "OMP_NUM_THREADS")}
            subprocess.run(["bash", str(ROOT / "scripts/controlla.sh"), "--solo", step],
                           env={**clean, "PATH": f"{tmp}:{os.environ['PATH']}", **env},
                           check=True, capture_output=True, text=True)
            return seen.read_text(encoding="utf-8").strip().split("build/release ")[1]

    def test_the_limit_of_the_machine(self):
        self.assertEqual(self.jobs("compila", OMP_NUM_THREADS="4"), "--parallel 4")
        self.assertIn("--parallel 4 ", self.jobs("test", OMP_NUM_THREADS="4"))

    def test_every_processor_without_a_limit(self):
        self.assertEqual(self.jobs("compila"), "--parallel 12")

    def test_getconf_without_nproc(self):
        self.assertEqual(self.jobs("compila", nproc="exit 127"), "--parallel 14")

    def test_ss_jobs_wins(self):
        self.assertEqual(self.jobs("compila", OMP_NUM_THREADS="4", SS_JOBS="2"), "--parallel 2")


if __name__ == "__main__":
    unittest.main()
