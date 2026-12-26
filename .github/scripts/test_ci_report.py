#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""ci_report.py lists the run that counts for each workflow of a commit, without the report's own runs."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ci_report  # noqa: E402


def run(run_id, workflow_id, name, attempt=1, conclusion="success"):
    return {"id": run_id, "workflow_id": workflow_id, "name": name,
            "run_attempt": attempt, "conclusion": conclusion,
            "status": "in_progress" if conclusion is None else "completed",
            "path": f".github/workflows/{name.lower().replace(' ', '-')}.yml"}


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

    def conclusions(self, runs):
        """The counted conclusion of each workflow, the same for the runs in either order."""
        got = {r["name"]: r["conclusion"] for r in self.listed(runs)}
        self.assertEqual({r["name"]: r["conclusion"] for r in self.listed(runs[::-1])}, got)
        return got

    def test_a_cancelled_twin_of_another_workflow_is_not_counted(self):
        # One push started two runs of CI and of Docs; the concurrency group cancelled one of each.
        runs = [run(41, 1, "CI", conclusion="cancelled"), run(42, 1, "CI"),
                run(51, 3, "Docs"), run(52, 3, "Docs", conclusion="cancelled")]
        self.assertEqual(self.conclusions(runs), {"CI": "success", "Docs": "success"})
        self.assertEqual(ci_report.find_problems(self.listed(runs), [], True), [])

    def test_a_twin_that_still_runs_is_waited_for(self):
        runs = [run(41, 1, "CI", conclusion="cancelled"), run(42, 1, "CI", conclusion=None)]
        self.assertEqual(self.conclusions(runs), {"CI": None})
        self.assertEqual([r["status"] for r in self.listed(runs)], ["in_progress"])

    def test_a_workflow_whose_every_run_was_cancelled_counts_as_cancelled(self):
        runs = [run(41, 1, "CI", conclusion="cancelled"), run(42, 1, "CI", conclusion="cancelled")]
        self.assertEqual(self.conclusions(runs), {"CI": "cancelled"})
        self.assertEqual(ci_report.find_problems(self.listed(runs), [], True), ["CI cancelled"])

    def test_of_two_runs_that_were_not_cancelled_the_newer_counts(self):
        self.assertEqual(self.conclusions([run(41, 1, "CI", conclusion="failure"), run(42, 1, "CI")]),
                         {"CI": "success"})
        self.assertEqual(self.conclusions([run(41, 1, "CI"), run(42, 1, "CI", conclusion="failure")]),
                         {"CI": "failure"})

    def test_a_cancelled_run_that_was_run_again_counts_its_new_attempt(self):
        runs = [run(41, 1, "CI", conclusion="cancelled"),
                run(41, 1, "CI", attempt=2, conclusion="success"),
                run(42, 1, "CI", conclusion="cancelled")]
        self.assertEqual(self.conclusions(runs), {"CI": "success"})


if __name__ == "__main__":
    unittest.main()
