"""Замер запуска CLI, меню и диагностических вариантов на одинаковых сценариях."""

import argparse
import csv
from dataclasses import dataclass
from contextlib import contextmanager
import os
from pathlib import Path
import platform
import re
import signal
import statistics
import subprocess
import tempfile
import time
from typing import Optional


@dataclass(frozen=True)
class Case:
    workload: str
    method: str
    command: tuple
    steps: str = ""
    marker: str = ""
    cwd: Optional[Path] = None
    environment: tuple = ()


DEMOS = {
    "unq": "Деструктор Derived вызван",
    "array": "после перемещения",
    "shared": "Последний владелец",
    "containers": "Immutable сохраняет",
    "all": "Immutable сохраняет",
}
PLAY = {
    "unq": (1, 1, 1, 42, 2, 1, -8, 3, 1, 2, 6, 4, 1, 2, 1, 2, 7, 5, 2, 0, 0),
    "array": (2, 1, 1, 2, 5, 6, 2, 1, 0, 7, 3, 1, 2, 5, 4, 1, 0, 0),
    "shared": (3, 1, 1, 7, 2, 1, 2, 3, 2, 3, 4, 3, 9, 5, 1, 5, 3, 0, 0),
    "containers": (3, 1, 1, 5, 0, 4, 1, 1, 3, 1, 6, 1, 0, 99, 7, 2, 0, 2,
                   2, 0, 4, 1, 1, 3, 2, 5, 1, 5, 2, 0, 0),
}


def stdin(*steps):
    return "".join(f"{step}\n" for step in steps)


def commands(build):
    app = build / "smart-pointers"
    tests = build / "tests"
    yield Case("help", "cli", (app, "--help"), marker="--bench --list")
    yield Case("menu_exit", "menu", (app,), stdin(0), "Ваш выбор")
    yield Case("bench_list", "cli", (app, "--bench", "--list"), marker="allocate_read_destroy")
    for number, (demo, marker) in enumerate(DEMOS.items(), 1):
        yield Case(f"demo_{demo}", "cli", (app, "--demo", demo), marker=marker)
        yield Case(f"demo_{demo}", "menu", (app,), stdin(number, 0), marker)
    for section, steps in PLAY.items():
        marker = "Сессия завершена"
        yield Case(f"play_{section}", "cli", (app, "--play"), stdin(*steps), marker)
        yield Case(f"play_{section}", "menu", (app,), stdin(9, *steps, 0), marker)
    for group in ("all", "unq", "array", "shared", "integration", "heap"):
        args = () if group == "all" else (group,)
        marker = "tests passed; memory balance checked"
        yield Case(f"test_{group}", "cli", (app, "--test", *args), marker=marker)
        yield Case(f"test_{group}", "standalone", (tests, *args), marker=marker)
        if group == "all":
            yield Case("test_all", "menu", (app,), stdin(6, 0), marker)


@contextmanager
def tools(build):
    with tempfile.TemporaryDirectory(prefix="smart-pointers-profile-") as temporary:
        steps = stdin(*(step for section in PLAY.values() for step in section[:-1]), 0)
        test_marker = "tests passed; memory balance checked"
        play_marker = "Сессия завершена"
        cases = []
        for method, suffix in (("normal", ""), ("ubsan", "-ubsan"), ("asan", "-asan")):
            cases.append(Case("test_all", method, (build / f"tests{suffix}",), marker=test_marker))
            cases.append(Case("play_all", method, (build / f"smart-pointers{suffix}", "--play"),
                              steps, play_marker))
        profile = ("LLVM_PROFILE_FILE", str(Path(temporary) / "bench.profraw"))
        cases.append(Case("test_all", "coverage", (build / "tests-coverage",), marker=test_marker,
                          environment=(profile,)))
        leaks = ("/usr/bin/leaks", "--noContent", "--atExit", "--")
        leaks_env = (("MallocScribble", "1"),)
        cases.append(Case("test_all", "leaks", (*leaks, build / "tests"), marker=test_marker,
                          environment=leaks_env))
        cases.append(Case("play_all", "leaks", (*leaks, build / "smart-pointers", "--play"),
                          steps, play_marker, environment=leaks_env))
        yield cases


@contextmanager
def profiles(build):
    with tempfile.TemporaryDirectory(prefix="smart-pointers-bench-") as temporary:
        root = Path(temporary)
        app = build / "smart-pointers"
        cases = []
        menu = root / "menu"
        menu.mkdir()
        for size, number in (("quick", 7), ("full", 8)):
            cases.append(Case(f"bench_{size}", "cli", (app, "--bench", f"--{size}",
                                                       "--output", root / size), marker="operations.csv"))
            cases.append(Case(f"bench_{size}", "menu", (app,), stdin(number, 0), "operations.csv", cwd=menu))
        yield cases


def measure(case, timeout):
    start = time.perf_counter_ns()
    env = dict(os.environ, **dict(case.environment)) if case.environment else None
    try:
        process = subprocess.Popen(case.command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, encoding="utf-8", errors="replace",
                                   start_new_session=True, env=env, cwd=case.cwd)
    except FileNotFoundError:
        return None, "unavailable", str(case.command[0])
    except OSError as error:
        return None, "launch_error", str(error)
    with process:
        try:
            output, _ = process.communicate(case.steps, timeout=timeout)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            process.communicate()
            return None, "timeout", f"{timeout:g} s"
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if case.method == "leaks":
        if "Couldn't get task port" in output:
            return None, "unavailable", "task port denied"
        report = re.search(r"Process \d+: (\d+) leaks? for", output)
        if report and int(report.group(1)):
            return None, "leaks_found", report.group(1) + " blocks"
        if not report:
            return None, "unexpected_output", "missing leak report"
    if process.returncode != 0:
        return None, "command_failed", f"exit {process.returncode}"
    if case.marker.casefold() not in output.casefold() or re.search(r"^(FAIL |Ошибка: )", output, re.M):
        return None, "unexpected_output", f"expected {case.marker}"
    if case.workload.startswith("test_") and not successful_tests(output):
        return None, "unexpected_output", "test totals differ"
    if case.workload.startswith("play_"):
        created = re.findall(r"Создан объект #(\d+)", output)
        destroyed = re.findall(r"Уничтожен объект #(\d+)", output)
        if sorted(created) != sorted(destroyed):
            return None, "unexpected_output", "object lifetimes differ"
    return elapsed, "ok", ""


def successful_tests(output):
    totals = re.findall(r"(\d+)/(\d+) tests passed", output)
    return bool(totals) and all(passed == total and int(total) > 0 for passed, total in totals)


def write_comparison(cases, args):
    times = [[] for _ in cases]
    statuses = []
    for case in cases:
        _, status, detail = measure(case, args.timeout)
        statuses.append((status, detail))
    for round_index in range(args.rounds):
        for offset in range(len(cases)):
            index = (round_index + offset) % len(cases)
            if statuses[index][0] != "ok":
                continue
            elapsed, status, detail = measure(cases[index], args.timeout)
            statuses[index] = status, detail
            if status == "ok":
                times[index].append(elapsed)

    args.output.mkdir(parents=True, exist_ok=True)
    path = args.output / f"{args.mode}.csv"
    with path.open("w", encoding="utf-8", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(("workload", "method", "rounds", "successful_rounds",
                         "median_ms", "min_ms", "max_ms", "status", "detail"))
        for case, values, (status, detail) in zip(cases, times, statuses):
            fields = (statistics.median(values), min(values), max(values)) if status == "ok" else ("", "", "")
            writer.writerow((case.workload, case.method, args.rounds, len(values), *fields, status, detail))
            shown = f"{fields[0]:.3f} ms" if status == "ok" else f"{status} ({detail})"
            print(f"{case.workload:20} {case.method:12} {shown}")
    (args.output / f"{args.mode}-environment.txt").write_text(
        f"system={platform.platform()}\npython={platform.python_version()}\n"
        f"clock=perf_counter_ns\nrounds={args.rounds}\ntimeout_s={args.timeout:g}\n"
        f"warmup_per_case=1\n"
        f"scope=startup + workload + captured output + exit\nbuild={args.build}\n"
        f"leaks_options=MallocScribble=1 --noContent --atExit\n", encoding="utf-8")
    print(path)
    return int(any(status not in {"ok", "timeout", "unavailable"} or
                   (args.mode != "tools" and status != "ok")
                   for status, _ in statuses))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("commands", "tools", "profiles"))
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--output", type=Path, default=Path("results/full"))
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--timeout", type=float, default=30)
    args = parser.parse_args()
    if not 1 <= args.rounds <= 30 or not 0 < args.timeout <= 3600:
        parser.error("rounds must be 1..30 and timeout must be 0..3600 seconds")
    args.build = args.build.resolve()
    if args.mode == "commands":
        return write_comparison(list(commands(args.build)), args)
    prepare = tools if args.mode == "tools" else profiles
    with prepare(args.build) as cases:
        return write_comparison(cases, args)


if __name__ == "__main__":
    raise SystemExit(main())
