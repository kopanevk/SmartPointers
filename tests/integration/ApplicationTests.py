"""Проверки настоящего исполняемого файла: меню, аргументы и результаты замеров."""

import csv
import math
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


BINARY = str(Path(sys.argv.pop(1)).resolve())


def run(*arguments, input_text="", expected=0):
    result = subprocess.run(
        [BINARY, *arguments], input=input_text, text=True,
        capture_output=True, timeout=40,
    )
    if result.returncode != expected:
        raise AssertionError(
            f"{arguments}: exit {result.returncode}, expected {expected}\n"
            f"{result.stdout}\n{result.stderr}"
        )
    return result.stdout


class ApplicationTests(unittest.TestCase):
    def test_help(self):
        text = run("--help")
        self.assertIn("--memory-limit-mib", text)
        self.assertIn("--bench --list", text)
        self.assertIn("--play", text)
        self.assertIn("--test [unq|array|shared|integration|heap]", text)

    def test_menu_eof(self):
        self.assertIn("Ваш выбор", run())

    def test_menu_recovers_from_invalid_input(self):
        text = run(input_text="wrong\n 2 \n0\n")
        self.assertIn("Нет такого пункта", text)
        self.assertIn("Индекс 5 отклонён", text)

    def test_all_demos(self):
        text = run("--demo")
        self.assertEqual(text.count("Создан объект"), 3)
        self.assertEqual(text.count("Уничтожен объект"), 3)
        self.assertIn("Деструктор Derived вызван", text)
        self.assertIn("Последний владелец: 1", text)
        self.assertIn("[1, 2, 3]; результат Append: [1, 2, 3, 4]", text)

    def test_test_suite_selection_and_repeated_menu_run(self):
        text = run("--test", "shared")
        self.assertRegex(text, r"9/9 tests passed")
        self.assertNotIn("[integration]", text)
        text = run("--test", "integration")
        self.assertIn("[integration]", text)
        self.assertRegex(text, r"8/8 tests passed")
        self.assertNotIn("[unq]", text)
        text = run(input_text="6\n6\n0\n")
        reports = re.findall(r"(\d+)/(\d+) tests passed", text)
        self.assertEqual(len(reports), 2)
        self.assertTrue(all(passed == total and int(total) > 0 for passed, total in reports))

    def test_invalid_arguments(self):
        commands = [
            ("--unknown",), ("--help", "extra"), ("--demo", "unknown"),
            ("--play", "extra"),
            ("--test", "unknown"), ("--test", "list"), ("--bench", "--max"),
            ("--bench", "--max", "0"), ("--bench", "--max", "-1"),
            ("--bench", "--max", "100000001"), ("--bench", "--max", "12junk"),
            ("--bench", "--rounds", "0"), ("--bench", "--rounds", "31"),
            ("--bench", "--memory-limit-mib", "0"), ("--bench", "--wat"),
            ("--bench", "--output", ""),
            ("--bench", "--suite"), ("--bench", "--suite", "unknown"),
            ("--bench", "--list", "--quick"),
        ]
        for command in commands:
            with self.subTest(command=command):
                run(*command, expected=2)

    def test_benchmark_values(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary) / "path with spaces"
            run("--bench", "--max", "37", "--rounds", "3", "--output", str(directory))
            with (directory / "results.csv").open() as source:
                rows = list(csv.DictReader(source))
            self.assertEqual(len(rows), 15)
            self.assertEqual({int(row["n"]) for row in rows}, {1, 10, 37})
            for row in rows:
                self.assertEqual(row["status"], "ok")
                n = int(row["n"])
                self.assertEqual(int(row["checksum"]), n * (n - 1))
                total = float(row["total_ms"])
                phases = sum(float(row[key]) for key in ("create_ms", "access_ms", "destroy_ms"))
                self.assertTrue(math.isclose(total, phases, rel_tol=1e-8))
                self.assertGreater(total, 0)
                self.assertLessEqual(float(row["min_ms"]), total)
                self.assertGreaterEqual(float(row["max_ms"]), total)
                self.assertGreaterEqual(int(row["memory_bytes"]), n * 16)
                per_object = 3 if row["method"] == "ShrdPtr" else 1
                self.assertEqual(int(row["allocations"]), n * per_object + 1)
            self.assertEqual({row["method"] for row in rows},
                             {"raw", "UnqPtr", "ShrdPtr", "std_unique", "std_shared"})
            self.assertIn("max_objects=37", (directory / "environment.txt").read_text())
            with (directory / "operations.csv").open() as source:
                operations = list(csv.DictReader(source))
            self.assertEqual({row["suite"] for row in operations},
                             {"unq", "array", "shared", "containers"})
            listed = run("--bench", "--list").splitlines()[1:]
            expected = set()
            for line in listed:
                suite, scenario, methods = re.fullmatch(r"(\w+): (\w+) \(([^)]+)\)", line).groups()
                expected.update((suite, scenario, method) for method in methods.split(", "))
            self.assertCountEqual([(row["suite"], row["scenario"], row["method"], int(row["n"]))
                                   for row in operations],
                                  [(*case, n) for case in expected for n in (1, 10, 37)])
            for row in operations:
                self.assertEqual(row["status"], "ok")
                self.assertGreaterEqual(float(row["ns_per_op"]), 0)
                self.assertLessEqual(float(row["min_ns_per_op"]), float(row["ns_per_op"]))
                self.assertLessEqual(float(row["ns_per_op"]), float(row["max_ns_per_op"]))
            copies = [row for row in operations if row["suite"] == "shared" and row["scenario"] == "copy"]
            for row in copies:
                self.assertEqual(int(row["allocations"]), 0)
                self.assertEqual(int(row["extra_peak_bytes"]), 0)
                n = int(row["n"])
                self.assertEqual(int(row["checksum"]), n * (n - 1) // 2)

    def test_benchmark_suite_selection(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            run("--bench", "--suite", "array", "--max", "1", "--rounds", "1", "--output", temporary)
            self.assertFalse((directory / "results.csv").exists())
            with (directory / "operations.csv").open() as source:
                rows = list(csv.DictReader(source))
            self.assertEqual({row["suite"] for row in rows}, {"array"})
            self.assertIn("suite=array", (directory / "environment.txt").read_text())

    def test_memory_limit_is_reported(self):
        with tempfile.TemporaryDirectory() as directory:
            run("--bench", "--max", "10000", "--rounds", "1",
                "--memory-limit-mib", "1", "--output", directory)
            with (Path(directory) / "results.csv").open() as source:
                rows = list(csv.DictReader(source))
            self.assertTrue(any(row["status"] == "skipped_memory_limit" for row in rows))
            self.assertTrue(any(row["status"] == "ok" and row["n"] == "10000" for row in rows))
            with (Path(directory) / "operations.csv").open() as source:
                operations = list(csv.DictReader(source))
            skipped = [row for row in operations if row["status"] == "skipped_memory_limit"]
            self.assertTrue(skipped)
            self.assertTrue(all(not row["ns_per_op"] for row in skipped))

    def test_unusable_output_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            file = Path(directory) / "existing-file"
            file.write_text("keep me")
            run("--bench", "--output", str(file), expected=1)
            self.assertEqual(file.read_text(), "keep me")


class PlaygroundTests(unittest.TestCase):
    def play(self, *steps):
        return run("--play", input_text="\n".join(str(step) for step in steps) + "\n")

    def states(self, text):
        return [part.split("\n\n", 1)[0] for part in text.split("\nСостояние:\n")[1:]]

    def check_lifetimes(self, text, expected):
        created = re.findall(r"Создан объект #(\d+)", text)
        destroyed = re.findall(r"Уничтожен объект #(\d+)", text)
        self.assertEqual(len(created), expected)
        self.assertEqual(len(set(created)), expected)
        self.assertCountEqual(created, destroyed)

    def test_menu_entry_and_new_session(self):
        text = run(input_text="9\n1\n1\n1\n7\n0\n0\n9\n0\n0\n")
        self.assertEqual(text.count("Интерактивная песочница"), 2)
        self.assertIn("U1: пусто", self.states(text)[-1])
        self.check_lifetimes(text, 1)

    def test_unique_move_replace_edit_swap_and_reset(self):
        text = self.play(
            1,                  # Раздел UnqPtr.
            1, 1, 42,           # U1 -> #1.
            1, 2, 7,            # U2 -> #2.
            3, 1, 2,            # U1 перемещается в занятый U2; #2 удаляется.
            2, 2, -5,           # Меняем значение #1.
            6,                  # Обмениваем U1 и U2.
            3, 1, 1,            # Самоперемещение.
            5, 1, 5, 1,         # Reset и повторный Reset.
            0, 0,
        )
        states = self.states(text)
        self.assertIn("U1: пусто", states[3])
        self.assertIn("U2: #1 = 42", states[3])
        self.assertIn("U1: #1 = -5", states[6])
        self.assertIn("U1: пусто", states[-1])
        self.assertLess(text.index("Уничтожен объект #2"), text.index("Сессия завершена"))
        self.check_lifetimes(text, 2)

    def test_unique_to_shared_preserves_identity_between_sections(self):
        text = self.play(
            1, 1, 1, 88, 4, 1, 2, 0,  # Создать U1, передать в S2, сменить раздел.
            3, 2, 2, 3, 4, 3, 91, 0, 0,
        )
        self.assertIn("U1: пусто", self.states(text)[2])
        final = self.states(text)[-1]
        self.assertIn("S2: #1 = 91; владельцев: 2", final)
        self.assertIn("S3: #1 = 91; владельцев: 2", final)
        self.check_lifetimes(text, 1)

    def test_shared_copy_move_edit_and_last_owner(self):
        text = self.play(
            3, 1, 1, 7,         # Создать S1.
            2, 1, 2,            # Скопировать в S2.
            4, 2, 88,           # Изменение видно через обе ссылки.
            3, 2, 3,            # Переместить S2 в S3.
            5, 1,               # Остался S3.
            5, 3, 0, 0,         # Удалить последнего владельца.
        )
        states = self.states(text)
        self.assertIn("S1: #1 = 88; владельцев: 2", states[3])
        self.assertIn("S2: #1 = 88; владельцев: 2", states[3])
        self.assertIn("S2: пусто; владельцев: 0", states[4])
        self.assertIn("S3: #1 = 88; владельцев: 2", states[4])
        last_owner = "S3: #1 = 88; владельцев: 1"
        self.assertIn(last_owner, states[5])
        self.assertLess(text.index(last_owner), text.index("Уничтожен объект #1"))
        self.assertLess(text.index("Уничтожен объект #1"), text.index("Сессия завершена"))
        self.check_lifetimes(text, 1)

    def test_shared_replacement_and_self_operations(self):
        text = self.play(
            3, 1, 1, 7, 1, 2, 9,  # Два разных объекта.
            2, 1, 3, 2, 1, 2,     # S2 заменяется копией S1; #2 удаляется.
            1, 1, 15,             # Новый #3 в S1, старый #1 жив в S2 и S3.
            2, 1, 1, 3, 1, 1,     # Самокопирование и самоперемещение.
            0, 0,
        )
        final = self.states(text)[-1]
        self.assertIn("S1: #3 = 15; владельцев: 1", final)
        self.assertIn("S2: #1 = 7; владельцев: 2", final)
        self.assertIn("S3: #1 = 7; владельцев: 2", final)
        self.assertLess(text.index("Уничтожен объект #2"), text.index("Создан объект #3"))
        self.check_lifetimes(text, 3)

    def test_empty_sources_and_empty_access(self):
        text = self.play(
            1, 2, 1,             # Изменить пустой U1: ошибка до запроса значения.
            1, 2, 4, 3, 1, 2,   # Пустой U1 заменяет непустой U2.
            0, 3, 4, 1,         # Изменить пустой S1.
            1, 2, 6, 2, 1, 2,   # Скопировать пустой S1 в занятый S2.
            1, 3, 8, 3, 1, 3,   # Переместить пустой S1 в занятый S3.
            0, 0,
        )
        self.assertEqual(text.count("Ошибка: указатель пуст"), 2)
        final = self.states(text)[-1]
        for slot in ("U1", "U2", "S1", "S2", "S3"):
            self.assertIn(f"{slot}: пусто", final)
        self.check_lifetimes(text, 3)

    def test_array_values_move_swap_and_reset(self):
        text = self.play(
            2, 1, 1, 3, 10, -20, 30,  # Создать A1 из введённых значений.
            1, 2, 1, 99,               # Создать A2, который будет заменён.
            2, 1, 1, -7,               # A1[1] = -7.
            3, 1, 2, 5,                # Переместить в A2 и обменять массивы.
            3, 1, 1,                   # Самоперемещение.
            4, 1, 1, 2, 0,             # Освободить A1, создать массив длины 0 в A2.
            0, 0,
        )
        states = self.states(text)
        self.assertIn("A1: [10, -7, 30]; размер: 3", states[3])
        self.assertIn("A1: []; размер: 0", states[4])
        self.assertIn("A2: [10, -7, 30]; размер: 3", states[4])
        self.assertIn("A1: [10, -7, 30]; размер: 3", states[6])
        self.assertIn("A1: []; размер: 0", states[-1])
        self.assertIn("A2: []; размер: 0", states[-1])

    def test_array_bounds_and_cancelled_replacement_preserve_values(self):
        text = self.play(
            2, 1, 1, 2, 5, 6,
            2, 1, -1, 2, 1, 2, 2, 2, 0,  # Отрицательный индекс, size и пустой A2.
            1, 1, 3, 8, "q",              # Отмена посреди ввода нового массива.
            0, 0,
        )
        self.assertEqual(text.count("Ошибка: индекс вне границ"), 3)
        self.assertIn("Действие отменено", text)
        self.assertIn("A1: [5, 6]; размер: 2", self.states(text)[-1])

    def test_containers_keep_share_edit_and_return_ownership(self):
        text = self.play(
            3, 1, 1, 5, 0,             # Создать S1.
            4, 1, 1, 3, 1, 0,          # Добавить его в оба контейнера.
            3, 5, 1, 0,                # Сбросить S1, объект живёт в контейнерах.
            4, 6, 1, 0, 99,            # Изменить объект через контейнер-массив.
            7, 2, 0, 2,                # Вернуть из списка владельца в S2.
            2, 0, 4, 0,                # Удалить из массива и списка.
            3, 5, 2, 0, 0,             # Удалить последнего владельца S2.
        )
        states = self.states(text)
        self.assertIn("S1: #1 = 5; владельцев: 3", states[3])
        self.assertIn("Контейнер-список: [0: #1 = 99 (владельцев: 2)]", states[5])
        self.assertIn("S2: #1 = 99; владельцев: 3", states[6])
        self.assertIn("Контейнер-массив: []", states[8])
        self.assertIn("Контейнер-список: []", states[8])
        self.assertIn("S2: #1 = 99; владельцев: 1", states[8])
        self.assertLess(text.index("S2: #1 = 99; владельцев: 1"), text.index("Уничтожен объект #1"))
        self.check_lifetimes(text, 1)

    def test_container_errors_and_capacity_recover(self):
        steps = [4, 1, 1, 2, -1, 4, 7, 1, 0, 0]  # Пустой источник и три недопустимых доступа.
        steps += [3, 1, 1, 7, 0, 4]
        for action in (1, 3):
            steps += [action, 1] * 21  # По 20 элементов, 21-й не добавляется.
        steps += [2, 0, 4, 1, 1, 3, 1]  # Удалить и снова добавить в оба контейнера.
        steps += [5, 1, 5, 2, 0, 0]      # Очистить оба контейнера.
        text = self.play(*steps)
        self.assertIn("Источник пуст", text)
        self.assertEqual(text.count("Ошибка: индекс вне границ"), 3)
        self.assertEqual(text.count("В контейнере уже 20 элементов"), 2)
        final = self.states(text)[-1]
        self.assertIn("Контейнер-массив: []", final)
        self.assertIn("Контейнер-список: []", final)
        self.assertIn("S1: #1 = 7; владельцев: 1", final)
        self.check_lifetimes(text, 1)

    def test_invalid_numbers_and_cancellation(self):
        text = self.play(
            "oops", 8, "q", 1, 1,       # Ошибки и отмена выбора раздела, затем создать U.
            0, 3, 1,                   # Неверные номера U, затем U1.
            "", "12junk", "99999999999999999999", "+7",
            1, 1, " q ",              # Отмена замены U1 сохраняет #1.
            0, 2, 1, 1, -1, 21, 1, 8, # Проверка границ размера массива.
            0, 0,
        )
        self.assertEqual(text.count("Введите целое число"), 9)
        final = self.states(text)[-1]
        self.assertIn("U1: #1 = 7", final)
        self.assertIn("A1: [8]; размер: 1", final)
        self.check_lifetimes(text, 1)

    def test_eof_during_prompts_releases_owned_objects(self):
        prefix = "3\n1\n1\n5\n0\n"  # S1 уже владеет объектом.
        tails = ("", "1\n", "1\n1\n", "1\n1\n1\n", "2\n1\n1\n3\n10\n")
        for tail in tails:
            with self.subTest(tail=tail):
                text = run("--play", input_text=prefix + tail)
                self.assertIn("Ввод завершён", text)
                self.check_lifetimes(text, 1)


if __name__ == "__main__":
    unittest.main()
