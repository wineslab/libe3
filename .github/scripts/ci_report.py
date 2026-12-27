#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""Post one consolidated CI report comment on a pull request (see issue #64).

Waits until every workflow run for the head commit has reached a terminal
state, then renders a single sticky comment: a verdict, a per-workflow status
table, whatever detail each workflow published as a `ci-report-*` artifact,
and -- only when every required check is green -- the fast-forward merge
command. Replaces the five per-workflow bot comments this repository used to
post, and the `merge-command` job that polled for them.

The workflow list is discovered from the API and the checkout, never
hardcoded: a new workflow appears in the report on its own.

This job is the required check of the ruleset, so its exit code is the verdict:
non-zero when a workflow failed, when one that the PR's changed files should have
started never did (see workflow_triggers.py), or when CI did not finish in time.
A workflow kept off by its own `paths` filter is not an error.

Usage:
  ci_report.py --repo OWNER/NAME --pr N --sha HEAD_SHA [--branch REF]
  ci_report.py --repo OWNER/NAME --pr N --sha HEAD_SHA --dry-run
"""
import argparse
import calendar
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

import workflow_triggers

MARKER = "<!-- ci-report -->"

# This job's own check name, which the ruleset requires. It is in progress for
# as long as the report waits, so it must never be waited on.
SELF_CONTEXT = "CI report"

# A finished run with one of these conclusions fails the report.
BAD_CONCLUSIONS = ("failure", "cancelled", "timed_out", "startup_failure",
                   "action_required", "stale")

# The per-workflow comments this report replaces. Removed from the thread on
# first run so a migrating PR does not keep six comments alive.
LEGACY_MARKERS = (
    "<!-- ready-to-merge -->",
    "<!-- e2e-dapp-results -->",
    "<!-- e2e-topologies-results -->",
    "<!-- mpmc-bench-results -->",
    "<!-- full-loop-latency-results -->",
)

# The per-commit build in commit-trailers.yml still gates its own steps on this
# job; the report only uses the name to label a run whose steps self-skipped.
GATE_JOB = "Detect code changes"
# The workflow whose `paths` filter says whether a PR changes code.
CODE_FILTER_WORKFLOW = "pr-tests.yml"
FRAGMENT_PREFIX = "ci-report-"


def gh(*args: str, check: bool = True) -> str:
    proc = subprocess.run(["gh", *args], capture_output=True, text=True)
    if check and proc.returncode != 0:
        raise RuntimeError(f"gh {' '.join(args)} failed: {proc.stderr.strip()}")
    return proc.stdout


def api(path: str, check: bool = True) -> object:
    out = gh("api", "-H", "Accept: application/vnd.github+json", path, check=check)
    return json.loads(out) if out.strip() else None


def api_paged(path: str, key: str | None = None) -> list:
    """Page through `path`, returning the concatenated items."""
    items: list = []
    page = 1
    joiner = "&" if "?" in path else "?"
    while True:
        chunk = api(f"{path}{joiner}per_page=100&page={page}")
        batch = chunk if key is None else (chunk or {}).get(key, [])
        if not batch:
            return items
        items.extend(batch)
        if len(batch) < 100:
            return items
        page += 1


def required_contexts(repo: str, branch: str) -> set[str] | None:
    """Effective required checks for `branch`, or None if they can't be read.

    Read from the rules API rather than a hardcoded list so the merge command
    cannot drift from whatever the ruleset currently requires.
    """
    rules = api(f"repos/{repo}/rules/branches/{branch}", check=False)
    if not isinstance(rules, list):
        return None
    for rule in rules:
        if rule.get("type") == "required_status_checks":
            checks = rule.get("parameters", {}).get("required_status_checks", [])
            return {c["context"] for c in checks}
    return set()


def head_sha(repo: str, pr: int) -> str:
    return (api(f"repos/{repo}/pulls/{pr}") or {})["head"]["sha"]


def counts_before(run: dict) -> tuple[bool, int]:
    """Which of two runs of one workflow for one commit the report counts: the larger.

    A run that was not cancelled comes before a cancelled one, and then the newer
    run, the one with the larger id.
    """
    return (run.get("conclusion") != "cancelled", run["id"])


def workflow_runs(repo: str, sha: str, self_run_id: str | None) -> list[dict]:
    """The run that counts for each workflow that ran for `sha`, excluding this report.

    Every run of the report's own workflow is left out, not only this one: one
    push can start two report runs for the same commit, and the concurrency group
    cancels one of them. Counting that run would fail every later report.

    One push can start two runs of any other workflow too, and the concurrency
    group cancels one of them. So of the runs of one workflow, a cancelled run
    counts only when every run was cancelled, and of the others the newest counts.
    Of each run, its newest attempt counts.
    """
    runs = api_paged(f"repos/{repo}/actions/runs?head_sha={sha}", "workflow_runs")
    attempts: dict[int, dict] = {}
    for run in runs:
        if self_run_id and str(run["id"]) == str(self_run_id):
            continue
        if run.get("name") == SELF_CONTEXT:
            continue
        current = attempts.get(run["id"])
        if current is None or run["run_attempt"] > current["run_attempt"]:
            attempts[run["id"]] = run
    counted: dict[int, dict] = {}
    for run in attempts.values():
        current = counted.get(run["workflow_id"])
        if current is None or counts_before(run) > counts_before(current):
            counted[run["workflow_id"]] = run
    return sorted(counted.values(), key=lambda r: r["name"].lower())


def check_runs(repo: str, sha: str) -> list[dict]:
    return api_paged(f"repos/{repo}/commits/{sha}/check-runs", "check_runs")


def run_jobs(repo: str, run_id: int) -> list[dict]:
    return api_paged(f"repos/{repo}/actions/runs/{run_id}/jobs", "jobs")


def changed_files(repo: str, pr: int) -> list[str]:
    return [f["filename"] for f in api_paged(f"repos/{repo}/pulls/{pr}/files")]


def wait_for_ci(repo: str, pr: int, sha: str, self_run_id: str | None,
                required: set[str] | None, expected: list[workflow_triggers.Trigger],
                deadline_s: int, poll_s: int) -> bool:
    """Block until every run, every expected workflow and every required context is terminal.

    Returns False if the deadline passed with work outstanding. Iterates over
    the *expected* workflows and the *required* list rather than over the runs
    and check-runs found: a workflow or a job that has not been created yet
    appears nowhere in those responses, so keying off them alone can conclude
    "everything found is done" while something has not started.
    """
    end = time.monotonic() + deadline_s
    while True:
        runs = workflow_runs(repo, sha, self_run_id)
        pending = [r["name"] for r in runs if r["status"] != "completed"]
        started = {os.path.basename(r["path"]) for r in runs}
        pending += [f"{t.name} (not started yet)" for t in expected if t.file not in started]
        seen = {c["name"]: c for c in check_runs(repo, sha)}
        for context in sorted(required or ()):
            check = seen.get(context)
            if check is None:
                pending.append(f"{context} (not created yet)")
            elif check["status"] != "completed":
                pending.append(context)

        if not pending:
            return True
        if time.monotonic() >= end:
            print(f"::warning::deadline reached with {len(pending)} check(s) outstanding: "
                  f"{', '.join(sorted(pending)[:8])}")
            return False
        if head_sha(repo, pr) != sha:
            print(f"head moved off {sha[:7]} while waiting; nothing to report")
            sys.exit(0)
        print(f"waiting on {len(pending)}: {', '.join(sorted(pending)[:6])}", flush=True)
        time.sleep(poll_s)


def duration(run: dict) -> str:
    started, ended = run.get("run_started_at"), run.get("updated_at")
    fmt = "%Y-%m-%dT%H:%M:%SZ"
    try:
        secs = calendar.timegm(time.strptime(ended, fmt)) - calendar.timegm(time.strptime(started, fmt))
    except (TypeError, ValueError):
        return "—"
    return f"{secs // 60}m{secs % 60:02d}s" if secs >= 0 else "—"


def classify(run: dict, jobs: list[dict], code_changed: bool) -> tuple[str, int]:
    """Human-readable result for a run, plus a sort rank (0 = worst)."""
    conclusion = run.get("conclusion")
    if run["status"] != "completed":
        return "⏳ still running", 0
    if conclusion == "failure":
        failed = [j["name"] for j in jobs if j.get("conclusion") == "failure"]
        detail = f" ({', '.join(failed[:3])})" if failed else ""
        return f"❌ failure{detail}", 0
    if conclusion in ("cancelled", "timed_out", "stale"):
        return f"⚪ {conclusion.replace('_', ' ')}", 1
    if conclusion == "skipped":
        return "⏭️ skipped", 3
    if conclusion == "success":
        gated = any(j["name"] == GATE_JOB for j in jobs)
        if gated and not code_changed:
            return "✅ success (steps skipped — no code changes)", 2
        return "✅ success", 2
    return f"• {conclusion or run['status']}", 2


def fragments(repo: str, runs: list[dict], workdir: str) -> dict[str, list[str]]:
    """Download every `ci-report-*` artifact, grouped by producing workflow."""
    collected: dict[str, list[str]] = {}
    for run in runs:
        arts = api_paged(f"repos/{repo}/actions/runs/{run['id']}/artifacts", "artifacts")
        for art in sorted(arts, key=lambda a: a["name"]):
            if not art["name"].startswith(FRAGMENT_PREFIX) or art.get("expired"):
                continue
            dest = os.path.join(workdir, str(run["id"]), art["name"])
            os.makedirs(dest, exist_ok=True)
            gh("run", "download", str(run["id"]), "--repo", repo,
               "-n", art["name"], "--dir", dest, check=False)
            for root, _, names in os.walk(dest):
                for name in sorted(names):
                    if not name.endswith(".md"):
                        continue
                    with open(os.path.join(root, name), encoding="utf-8") as handle:
                        text = handle.read().strip()
                    if text:
                        collected.setdefault(run["name"], []).append(text)
    return collected


def render(sha: str, branch: str, runs: list[dict], jobs_by_run: dict[int, list[dict]],
           kept_off: list[str], problems: list[str], detail: dict[str, list[str]],
           required: set[str] | None, checks: list[dict], code_changed: bool,
           complete: bool) -> str:
    short = sha[:7]
    by_name = {c["name"]: c for c in checks}
    gate_note = ""
    if required is None:
        green = all(c.get("conclusion") in ("success", "skipped", "neutral") for c in checks)
        gate_note = (" Required checks could not be read from the ruleset, so the verdict "
                     "covers every check on the commit.")
    else:
        green = all(by_name.get(ctx, {}).get("conclusion") == "success" for ctx in required)

    failed_ctx = sorted(ctx for ctx in (required or set())
                        if by_name.get(ctx, {}).get("conclusion") not in (None, "success"))
    if not complete:
        verdict = "⏳ CI did not finish inside the report window"
    elif problems:
        verdict = f"❌ {len(problems)} workflow problem{'s' if len(problems) > 1 else ''}"
    elif failed_ctx:
        verdict = f"❌ {len(failed_ctx)} required check{'s' if len(failed_ctx) > 1 else ''} failed"
    elif green:
        verdict = "✅ all checks passed"
    else:
        verdict = "⚠️ finished with non-successful checks"

    rows = []
    for run in runs:
        result, rank = classify(run, jobs_by_run.get(run["id"], []), code_changed)
        rows.append((rank, run["name"], result, duration(run),
                     f"[#{run['run_number']}]({run['html_url']})"))
    for name in kept_off:
        rows.append((4, name, "⏭️ not started (no changed file matches its `paths` filter)", "—", "—"))
    rows.sort(key=lambda row: (row[0], row[1].lower()))

    out = [MARKER, f"## CI report — `{short}` — {verdict}", ""]
    out += ["| Workflow | Result | Time | Run |", "|---|---|---|---|"]
    out += [f"| {name} | {result} | {took} | {link} |" for _, name, result, took, link in rows]
    out.append("")

    if problems:
        out += ["**Problems:** " + "; ".join(problems), ""]
    if failed_ctx:
        out += ["**Failing required checks:** " + ", ".join(f"`{c}`" for c in failed_ctx), ""]

    for workflow in sorted(detail):
        out += [f"<details><summary>{workflow}</summary>", "",
                "\n\n".join(detail[workflow]), "", "</details>", ""]

    if complete and green and not failed_ctx and not problems:
        out += ["### Ready to merge (fast-forward only)", "",
                "A maintainer can land the reviewed commits with:", "",
                "```bash", "git fetch origin",
                f"git checkout main && git merge --ff-only {sha} && git push origin main",
                "```", "",
                f"Head: `{sha}` (branch `{branch}`). If `--ff-only` fails as non-fast-forward, "
                "the branch must be rebased on the latest `main`.", ""]
    out.append(f"> One comment per PR, rewritten in place once every workflow for `{short}` "
               f"finished.{gate_note}")
    return "\n".join(out)


def post(repo: str, pr: int, body: str) -> None:
    comments = api_paged(f"repos/{repo}/issues/{pr}/comments")
    mine = next((c for c in comments if c["body"].startswith(MARKER)), None)
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8") as handle:
        json.dump({"body": body}, handle)
        payload = handle.name
    try:
        if mine:
            gh("api", f"repos/{repo}/issues/comments/{mine['id']}", "-X", "PATCH",
               "--input", payload)
            print(f"updated comment {mine['id']}")
        else:
            gh("api", f"repos/{repo}/issues/{pr}/comments", "-X", "POST", "--input", payload)
            print("posted a new report comment")
    finally:
        os.unlink(payload)

    for comment in comments:
        if comment["body"].lstrip().startswith(LEGACY_MARKERS):
            gh("api", f"repos/{repo}/issues/comments/{comment['id']}", "-X", "DELETE", check=False)
            print(f"removed superseded comment {comment['id']}")


def find_problems(runs: list[dict], expected: list[workflow_triggers.Trigger],
                  complete: bool) -> list[str]:
    """What makes the report fail: a failed run, a workflow that never started, a timeout."""
    started = {os.path.basename(run["path"]) for run in runs}
    problems = [f"{run['name']} {run['conclusion'].replace('_', ' ')}" for run in runs
                if run["status"] == "completed" and run.get("conclusion") in BAD_CONCLUSIONS]
    problems += [f"{t.name} should have started and did not" for t in expected
                 if t.file not in started]
    if not complete:
        problems.append("CI did not finish inside the report window")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True, help="OWNER/NAME")
    parser.add_argument("--pr", required=True, type=int)
    parser.add_argument("--sha", required=True, help="PR head SHA the report is about")
    parser.add_argument("--branch", default="?", help="PR head ref, for the merge hint")
    parser.add_argument("--base-branch", default="main", help="branch whose ruleset gates merging")
    parser.add_argument("--self-run-id", default=os.environ.get("GITHUB_RUN_ID"),
                        help="this workflow run, excluded from the wait set")
    parser.add_argument("--self-workflow", default="ci-report.yml",
                        help="this workflow's file name, excluded from the report")
    parser.add_argument("--workflows-dir", default=".github/workflows")
    parser.add_argument("--deadline-minutes", type=int, default=110)
    parser.add_argument("--poll-seconds", type=int, default=30)
    parser.add_argument("--dry-run", action="store_true",
                        help="render to stdout; post nothing and skip waiting")
    args = parser.parse_args()

    if head_sha(args.repo, args.pr) != args.sha:
        print(f"PR #{args.pr} has moved off {args.sha[:7]}; a later run will report")
        return 0

    required = required_contexts(args.repo, args.base_branch)
    if required is not None:
        required.discard(SELF_CONTEXT)
    files = changed_files(args.repo, args.pr)
    should_start, kept_off = workflow_triggers.expected(
        args.workflows_dir, files, args.self_workflow)
    code_changed = any(t.file == CODE_FILTER_WORKFLOW for t in should_start)

    complete = True
    if not args.dry_run:
        complete = wait_for_ci(args.repo, args.pr, args.sha, args.self_run_id, required,
                               should_start, args.deadline_minutes * 60, args.poll_seconds)

    runs = workflow_runs(args.repo, args.sha, args.self_run_id)
    if args.dry_run:
        complete = all(run["status"] == "completed" for run in runs)
    jobs_by_run = {run["id"]: run_jobs(args.repo, run["id"]) for run in runs}
    problems = find_problems(runs, should_start, complete)

    workdir = tempfile.mkdtemp(prefix="ci-report-")
    try:
        detail = fragments(args.repo, runs, workdir)
    finally:
        shutil.rmtree(workdir, ignore_errors=True)

    checks = [c for c in check_runs(args.repo, args.sha) if c["name"] != SELF_CONTEXT]
    body = render(args.sha, args.branch, runs, jobs_by_run, [t.name for t in kept_off],
                  problems, detail, required, checks, code_changed, complete)
    if args.dry_run:
        print(body)
        return 0
    try:
        post(args.repo, args.pr, body)
    except RuntimeError as exc:
        # A fork PR hands this job a read-only token, so commenting is not
        # possible. The comment is advisory: warn rather than failing a check
        # the contributor cannot act on. The verdict below still stands.
        print(f"::warning::could not post the CI report: {exc}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
