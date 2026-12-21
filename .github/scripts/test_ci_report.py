#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""ci_report.py lists the workflow runs of a commit without the report's own runs."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ci_report  # noqa: E402


def run(run_id, workflow_id, name, attempt=1, conclusion="success"):
    return {"id": run_id, "workflow_id": workflow_id, "name": name,
            "run_attempt": attempt, "conclusion": conclusion}


class WorkflowRuns(unittest.TestCase):
    def listed(self, runs, self_run_id="30"):
        with mock.patch.object(ci_report, "api_paged", return_value=runs):
            return ci_report.workflow_runs("o/r", "abc", self_run_id)

    def test_a_cancelled_sibling_report_run_is_not_listed(self):
        runs = [run(10, 1, "CI"), run(20, 2, "CI report", conclusion="cancelled"),
                run(30, 2, "CI report", conclusion=None)]
        self.assertEqual([r["name"] for r in self.listed(runs)], ["CI"])

    def test_an_earlier_failed_attempt_of_the_report_is_not_listed(self):
        runs = [run(10, 1, "CI"), run(30, 2, "CI report", attempt=2, conclusion=None),
                run(31, 2, "CI report", attempt=1, conclusion="failure")]
        self.assertEqual([r["name"] for r in self.listed(runs, self_run_id="30")], ["CI"])

    def test_the_newest_attempt_of_another_workflow_is_kept(self):
        runs = [run(10, 1, "CI", attempt=1, conclusion="failure"),
                run(10, 1, "CI", attempt=2, conclusion="success"),
                run(11, 3, "Docs")]
        got = {r["name"]: r["conclusion"] for r in self.listed(runs)}
        self.assertEqual(got, {"CI": "success", "Docs": "success"})


if __name__ == "__main__":
    unittest.main()
