"""Графики времени и памяти, таблица замеров из CSV бенчмарка."""

import argparse
import csv
from collections import defaultdict
import math
from pathlib import Path
import sys

COLORS = {"raw": "#4b5563", "UnqPtr": "#2563eb", "ShrdPtr": "#dc2626",
          "std_unique": "#08916d", "std_shared": "#9333ea"}
OPERATION_SUITES = {"unq", "array", "shared", "containers"}


def read_rows(path):
    with path.open(encoding="utf-8", newline="") as source:
        rows = list(csv.DictReader(source))
    if not rows:
        raise ValueError("CSV не содержит результатов")
    seen = set()
    for row in rows:
        row["n"] = int(row["n"])
        key = row["method"], row["n"]
        if row["method"] not in COLORS or row["n"] < 1 or key in seen:
            raise ValueError("Некорректный метод, N или повторяющаяся строка")
        seen.add(key)
        if row["status"] == "ok":
            for field in ("total_ms", "min_ms", "max_ms", "memory_bytes"):
                row[field] = float(row[field])
                if not math.isfinite(row[field]) or row[field] <= 0:
                    raise ValueError(f"Некорректное измерение {field}")
        elif row["status"] not in ("skipped_memory_limit", "allocation_failed"):
            raise ValueError("Неизвестный статус измерения")
    return rows


def make_plot(rows, directory):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    measured = [row for row in rows if row["status"] == "ok"]
    if not measured:
        raise ValueError("Нет успешных замеров для графика")
    fig, axes = plt.subplots(1, 2, figsize=(12, 5.4))
    for method, color in COLORS.items():
        series = sorted((row for row in measured if row["method"] == method), key=lambda row: row["n"])
        if not series:
            continue
        sizes = [row["n"] for row in series]
        style = {"color": color, "marker": "o", "markersize": 4, "label": method}
        axes[0].plot(sizes, [row["total_ms"] for row in series], **style)
        axes[0].fill_between(sizes, [row["min_ms"] for row in series],
                            [row["max_ms"] for row in series], color=color, alpha=0.12)
        axes[1].plot(sizes, [row["memory_bytes"] / 2**20 for row in series], **style)
    for axis in axes:
        axis.set_xscale("log")
        axis.set_yscale("log")
        axis.set_xlabel("N — одновременно хранимые объекты")
        axis.grid(True, which="major", alpha=0.25)
        axis.spines[["top", "right"]].set_visible(False)
    axes[0].set_ylabel("Создание + чтение + удаление, мс")
    axes[1].set_ylabel("Память блоков аллокатора, MiB")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="lower center", bbox_to_anchor=(0.5, 0.055), ncol=3, frameon=False)
    fig.suptitle("Умные указатели: время и память", fontsize=14)
    fig.text(0.5, 0.015, f"Медианный раунд и min–max. Память — malloc_size / malloc_usable_size, не RSS. Пропусков: {len(rows) - len(measured)}.",
             ha="center", fontsize=8)
    fig.tight_layout(rect=(0, 0.19, 1, 0.95))
    fig.savefig(directory / "benchmark.png", dpi=170)
    fig.savefig(directory / "benchmark.svg")
    plt.close(fig)


def read_operations(path):
    with path.open(encoding="utf-8", newline="") as source:
        rows = list(csv.DictReader(source))
    seen = set()
    for row in rows:
        row["n"] = int(row["n"])
        key = row["suite"], row["scenario"], row["method"], row["n"]
        if row["suite"] not in OPERATION_SUITES or row["n"] < 1 or key in seen:
            raise ValueError(f"Некорректный размер или повтор в {path}")
        seen.add(key)
        if row["status"] == "ok":
            for field in ("min_ns_per_op", "ns_per_op", "max_ns_per_op"):
                row[field] = float(row[field])
                if not math.isfinite(row[field]) or row[field] < 0:
                    raise ValueError(f"Некорректное измерение {field} в {path}")
        elif row["status"] not in ("skipped_memory_limit", "allocation_failed"):
            raise ValueError(f"Неизвестный статус в {path}")
    if not rows:
        raise ValueError(f"Пустой CSV {path}")
    return rows


def scenarios(rows):
    groups = defaultdict(list)
    for row in rows:
        groups[row["suite"], row["scenario"]].append(row)
    return groups


def plot_operations(rows, directory):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    figures = {}
    for suite in dict.fromkeys(row["suite"] for row in rows):
        groups = scenarios(row for row in rows if row["suite"] == suite)
        cols = min(3, len(groups))
        grid_rows = math.ceil(len(groups) / cols)
        fig, axes = plt.subplots(grid_rows, cols, figsize=(5 * cols, 3.2 * grid_rows),
                                 layout="constrained", squeeze=False)
        for axis, ((_, name), group) in zip(axes.flat, groups.items()):
            for method in dict.fromkeys(row["method"] for row in group):
                series = sorted((row for row in group if row["method"] == method and
                                 row["status"] == "ok" and row["ns_per_op"] > 0), key=lambda row: row["n"])
                if not series:
                    continue
                x = [row["n"] for row in series]
                line, = axis.plot(x, [row["ns_per_op"] for row in series], marker="o", ms=3, label=method)
                axis.fill_between(x, [row["min_ns_per_op"] for row in series],
                                  [row["max_ns_per_op"] for row in series], color=line.get_color(), alpha=0.1)
            axis.set(xscale="log", yscale="log", xlabel="N", ylabel="нс/операцию", title=name)
            axis.grid(alpha=0.2)
            if axis.lines:
                axis.legend(loc="best", fontsize=7, frameon=False)
            else:
                axis.text(0.5, 0.5, "Нет замеров", ha="center", transform=axis.transAxes)
        for axis in list(axes.flat)[len(groups):]:
            axis.set_visible(False)
        fig.suptitle(f"{suite} · медиана и диапазон раундов")
        name = f"operations-{suite}"
        fig.savefig(directory / f"{name}.png", dpi=140)
        fig.savefig(directory / f"{name}.svg")
        plt.close(fig)
        figures[suite] = f"{name}.png"
    return figures


def lifecycle_report(rows):
    if not rows:
        return []
    lines = ["## Жизненный цикл объектов", "",
             "Сценарий для пяти способов владения: создать N отдельных объектов, "
             "прочитать их значения, освободить объекты и массив указателей. "
             "N — одновременно живые объекты. Каждый повтор проверяет контрольную сумму и освобождение памяти.", "",
             "Память — доступные байты блоков new/new[] с округлением аллокатора; "
             "метаданные malloc, стек и RSS не учитываются. Время включает работу счётчиков аллокаций. "
             "std_shared использует std::make_shared. Числа характеризуют этот запуск, а не все программы.", "",
             "Приведён целый медианный по суммарному времени раунд (верхний центральный при чётном числе). "
             "Полоса показывает min/max раундов; пропущенные замеры не заменяются нулями.", "",
             "![Время и память](benchmark.png)", "",
             "| N | Метод | Время, мс | min–max, мс | Память, MiB | Аллокации | Статус |",
             "|---:|---|---:|---:|---:|---:|---|"]
    for row in rows:
        if row["status"] == "ok":
            values = (f"{row['total_ms']:.6g} | {row['min_ms']:.6g}–{row['max_ms']:.6g} | "
                      f"{row['memory_bytes'] / 2**20:.6g} | {row['allocations']}")
        else:
            values = "— | — | — | —"
        lines.append(f"| {row['n']} | {row['method']} | {values} | {row['status']} |")
    return lines + [""]


def operation_report(rows, figures):
    lines = []
    if not rows:
        return lines
    lines += ["## Операции с указателями и контейнерами", "",
              "Подготовка входа, проверка результата и освобождение временных данных за пределами "
              "операции исключены из времени. В таблице приведён наибольший N, для которого есть "
              "замеры всех вариантов сценария. Полные данные по размерам находятся в operations.csv.", "",
              "Доп. пик показывает прирост памяти над уже подготовленным входом в течение операции. "
              "Пик и аллокации указаны за пачку, время указано за операцию.", ""]
    for suite, figure in figures.items():
        lines += [f"### {suite}", "", f"![Замеры {suite}]({figure})", "",
                  "| Сценарий | Метод | N | Операций | нс/операцию | Доп. пик, байт | Аллокации |",
                  "|---|---|---:|---:|---:|---:|---:|"]
        for (_, name), group in scenarios(row for row in rows if row["suite"] == suite).items():
            by_size = defaultdict(list)
            methods = {row["method"] for row in group}
            for row in group:
                if row["status"] == "ok":
                    by_size[row["n"]].append(row)
            matched = max((n for n, variants in by_size.items() if len(variants) == len(methods)), default=0)
            if not matched:
                lines.append(f"| {name} | Нет общего N | — | — | — | — | — |")
                continue
            for row in by_size[matched]:
                timing = f"{row['ns_per_op']:.4g}" if row["ns_per_op"] > 0 else "ниже разрешения таймера"
                lines.append(f"| {name} | {row['method']} | {matched} | {row['operations']} | "
                             f"{timing} | {row['extra_peak_bytes']} | {row['allocations']} |")
        lines.append("")
    return lines


def process_report(input_directory):
    lines = []
    for mode, heading in (("commands", "CLI и меню"), ("tools", "Диагностика"),
                          ("profiles", "Быстрый и полный профили")):
        path = input_directory / f"{mode}.csv"
        if not path.is_file():
            continue
        lines += [f"## {heading}", "", "Время от запуска процесса до завершения и сбора вывода.", "",
                  "| Нагрузка | Метод | Медиана, мс | min–max, мс | Статус |",
                  "|---|---|---:|---:|---|"]
        with path.open(encoding="utf-8", newline="") as source:
            for row in csv.DictReader(source):
                if row["status"] == "ok":
                    times = f"{float(row['median_ms']):.4g} | {float(row['min_ms']):.4g}–{float(row['max_ms']):.4g}"
                else:
                    times = "— | —"
                detail = row["detail"].replace("|", "\\|").replace("\n", " ")
                status = row["status"] + (f" ({detail})" if detail else "")
                lines.append(f"| {row['workload']} | {row['method']} | {times} | {status} |")
        lines.append("")
    return lines


def write_report(lines, directory, environment):
    if environment.exists():
        lines += ["## Условия запуска", "", "```text", environment.read_text().rstrip(), "```"]
    (directory / "report.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", nargs="?", type=Path, default=Path("results/full"))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    input_directory = args.input if args.input.is_dir() else args.input.parent
    directory = args.output or input_directory
    try:
        environment = input_directory / "environment.txt"
        if args.input.is_dir():
            settings = (line.split("=", 1) for line in environment.read_text().splitlines() if "=" in line) if environment.exists() else ()
            suite = dict(settings).get("suite", "all")
            lifecycle_path = input_directory / "results.csv"
            operations_path = input_directory / "operations.csv"
            rows = read_rows(lifecycle_path) if suite in ("all", "lifecycle") and lifecycle_path.is_file() else []
            operations = read_operations(operations_path) if suite != "lifecycle" and operations_path.is_file() else []
            processes = process_report(input_directory)
        elif args.input.name == "operations.csv":
            rows, processes = [], []
            operations = read_operations(args.input)
        else:
            rows = read_rows(args.input)
            operations, processes = [], []
        if not (rows or operations or processes):
            raise ValueError("В каталоге нет CSV с результатами")
        directory.mkdir(parents=True, exist_ok=True)
        if rows and any(row["status"] == "ok" for row in rows):
            make_plot(rows, directory)
        figures = plot_operations(operations, directory) if operations else {}
        lines = ["# Результаты нагрузочных измерений", ""]
        lines += lifecycle_report(rows) + operation_report(operations, figures) + processes
        write_report(lines, directory, environment)
    except ImportError:
        print("Нужен matplotlib: python3 -m pip install -r scripts/benchmarks/requirements.txt", file=sys.stderr)
        return 1
    except (OSError, ValueError, KeyError) as error:
        print(f"Не удалось построить отчёт: {error}", file=sys.stderr)
        return 1
    print(f"Графики PNG/SVG и таблица: {directory / 'report.md'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
