# Умные указатели — команды

Вариант 2: `UnqPtr<T>`, `UnqPtr<T[]>`, `ShrdPtr<T>`. Нужны C++17 (Clang/GCC), Make и Python 3.
[Задание](docs/ДЗ-1.pdf) · [Тесты и покрытие](docs/COVERAGE.md) · [Архив исходных замеров](results/baseline/report.md)

## Структура проекта

```text
include/smartpointers/  Умные указатели и их шаблонные реализации
  containers/           Массивы, списки, последовательности и итераторы
src/
  app/                  Точка входа, меню, демонстрации и песочница
  benchmarks/           Сценарии и измерения производительности
  diagnostics/          Учёт выделений памяти
tests/
  unit/                 Тесты указателей и учёта памяти
  integration/          Тесты контейнеров и команд приложения
  support/              C++-раннер и общие помощники тестов
scripts/
  benchmarks/           Замеры CLI, графики и отчёты
  diagnostics/          Запуск тестов ASan с ограничением времени
docs/                   PDF задания и описание покрытия
results/                Профили full и quick, архив baseline
build/                  Бинарники и временные файлы сборки
```

Заголовки подключаются через `-Iinclude`, например `#include <smartpointers/UnqPtr.h>`.

Одиночный объект создаётся через `MakeUnq(значение)`. Фабрика выводит тип
объекта из значения. Чтобы указать тип явно и передать аргументы его конструктора,
используй `MakeUnq<T>(...)`. Каждый вызов создаёт свой объект. `Get()` даёт адрес
для доступа, а владение передаётся через `std::move`.

```cpp
auto owner = MakeUnq(5);
owner = MakeUnq<int>(10); // заменить объект
owner.Reset();           // уничтожить объект
```

## Команды

**Сборка и консоль**

```sh
cd /Users/kopanevk/labs/SmartPointers
make                                  # Собрать приложение и C++-тесты
make run                              # Главное меню; пункт 9 — песочница
./build/smart-pointers --play          # Сразу открыть песочницу
./build/smart-pointers --help          # Все аргументы запуска
./build/smart-pointers --demo all      # Готовые демонстрации
```

Вместо `all`: `unq`, `array`, `shared`, `containers`.
В песочнице `q` отменяет действие, `0` в меню возвращает назад; выход из сессии освобождает объекты.

**Тесты**

```sh
make test                             # Все проверки: заголовки, C++ и приложение
make check-headers                    # Только проверка добавленных заголовков
make check-console                    # Только проверки приложения и песочницы
./build/tests                         # Все C++-тесты
./build/tests shared                  # Одна группа C++-тестов
./build/smart-pointers --test shared   # Та же группа через приложение
```

Группы: `unq`, `array`, `shared`, `integration`, `heap`.
`integration` проверяет владение при использовании наших указателей в контейнерах; общих тестов старой `lib` нет.
Без имени группы запускаются все C++-тесты. После каждого проверяется баланс живых блоков, байтов и тестовых объектов.

**Санитайзеры: автоматические тесты и ручная проверка**

```sh
make ubsan                            # Все тесты с UBSan
make asan                             # Все тесты с ASan + UBSan

make build/smart-pointers-ubsan        # Только сборка приложения с UBSan
UBSAN_OPTIONS=print_stacktrace=1 ./build/smart-pointers-ubsan --play

make build/smart-pointers-asan         # Только сборка приложения с ASan + UBSan
./build/smart-pointers-asan --play
```

После сборки тестов можно запускать одну группу: `./build/tests-ubsan shared` или `./build/tests-asan shared`.

На macOS 26.4 и новее старый ASan из Apple Command Line Tools может зависнуть до `main()`
при инициализации в `dyld`. Исправление есть в LLVM 22.1.3 и новее.
[Исправление LLVM](https://github.com/llvm/llvm-project/pull/182943)

```sh
brew install llvm@22                   # Один раз, если LLVM 22 ещё не установлен
make asan
```

Make автоматически выбирает Homebrew LLVM 22 для двух целей сборки с ASan.
Свой компилятор можно указать через `make asan ASAN_CXX=/path/to/clang++`.
Запуск C++-тестов в `make asan` ограничен 30 секундами, чтобы зависание завершалось ошибкой.

**Поиск утечек памяти на macOS**

Штатная утилита `leaks` проверяет обычную сборку (без ASan). Устанавливать Valgrind не нужно.

```sh
make leaks                             # Обычные тесты, затем проверка C++-тестов и всех демо
make leaks-play                        # Проверить свой сценарий в интерактивной песочнице
MallocScribble=1 /usr/bin/leaks --noContent --atExit -- ./build/tests shared  # Только ShrdPtr (после сборки)
```

Завершайте песочницу через `0` (из подраздела сначала вернитесь в главное меню песочницы),
а не через `Ctrl+C`: так отработают деструкторы и появится отчёт. В строке `N leaks for … total leaked bytes`
смотрите число утечек и объём памяти. При утечке найдите в стеке выделения первый кадр из кода проекта;
он показывает, где память выделили, а не обязательно где потеряли владельца.
`--noContent` не даёт инструменту печатать содержимое блоков памяти. Если `leaks` не может
получить `task port` из песочницы IDE, запустите команду в обычном Terminal.

Нулевой результат относится только к пройденным сценариям. Для роста памяти, на которую ещё есть ссылки,
используйте Instruments → Allocations. Для выхода за границы и обращения после освобождения — `make asan`.
Счётчики нашего `Heap` проверяются отдельно в C++-тестах и бенчмарках.

**Покрытие тестами — нужен Clang с LLVM**

Отчёт охватывает `UnqPtr.tpp` и `ShrdPtr.tpp`.

```sh
make coverage
open build/coverage/index.html        # Открыть HTML-отчёт на macOS
# Вариант для Linux:
make coverage CXX=clang++ LLVM_COV=llvm-cov LLVM_PROFDATA=llvm-profdata
```

**Бенчмарки — обычная сборка без санитайзеров**

```sh
make bench-quick                      # Все наборы до 10 000 элементов, 3 раунда → results/quick
make bench                            # Полный профиль, 5 раундов → results/full
./build/smart-pointers --bench --list
./build/smart-pointers --bench --quick --suite shared
./build/smart-pointers --bench --suite containers --max 5000 --rounds 5 --output results/custom
```

| Набор | Сравнения | CSV |
|---|---|---|
| `lifecycle` | Создание, чтение и освобождение объектов через raw, `UnqPtr`, `ShrdPtr`, `std::unique_ptr` и `std::make_shared` | `results.csv` |
| `unq` | Запись, перемещение в пустой или занятый слот, обмен, `Release`, `Reset`, замена, переход к базовому типу, обращение к пустому указателю | `operations.csv` |
| `array` | Инициализация, чтение и запись по индексу, исключение на границе, перенос владения, обмен, освобождение, замена и изменение размера | `operations.csv` |
| `shared` | Копирование и перемещение, замена занятого владельца, запись, обмен, счётчик, сброс последнего или одного из владельцев, переход из уникального владения | `operations.csv` |
| `containers` | Массив и список, mutable и immutable, добавление, вставка, удаление, обход, индекс, срез, объединение, builders и совместное владение в контейнере | `operations.csv` |

Без `--suite` запускаются все наборы. Для выбранного набора каталог по умолчанию содержит его имя,
например `results/quick/shared`. Полный профиль доходит до 1 000 000 объектов в `lifecycle`,
до 100 000 в микробенчмарках и до 10 000 в замере исключений на пустом указателе.
Допустимы `--max` от 1 до 100 000 000, `--rounds` от 1 до 30 и `--memory-limit-mib` от 1 до 65 536.
Размеры идут по степеням десяти с добавлением конечного `N`. Лимит памяти проверяется по оценке до запуска.

В `operations.csv` время указано в наносекундах на операцию. Подготовка входа и проверка результата
выполняются за пределами замера. `operations` показывает, сколько операций выполнено за пачку.
`extra_peak_bytes` и `allocations` показывают прирост пика памяти и число выделений за пачку сверх входа.
Нулевой замер времени возможен на границе разрешения таймера. Настройки сборки и запуска сохраняются в `environment.txt`.

**Бенчмарки запуска команд и инструментов**

```sh
make bench-commands                  # CLI, пункты меню, все демо, разделы песочницы и группы тестов
make bench-tools BENCH_TIMEOUT=10    # Сравнение обычной сборки, UBSan, ASan, LLVM coverage и macOS leaks
make bench-profiles BENCH_TIMEOUT=120 # Полное время выполнения --quick и --full через CLI и меню
```

Результаты сохраняются в `results/full` в файлах `commands.csv`, `tools.csv` и `profiles.csv`. Эти замеры включают старт процесса,
выполнение и сбор вывода. `bench-tools` прогоняет все C++-тесты и общую сессию песочницы;
LLVM coverage замеряется на C++-тестах. Быстрый и полный профили обрабатывают разные размеры. Для настроек сборки
отдельного тестового бинарника и приложения см. `Makefile`. Значения `BENCH_ROUNDS` и `BENCH_TIMEOUT`
задают число раундов и лимит времени одного запуска. `timeout` и `unavailable` видны отдельными статусами.
Для `leaks` может понадобиться запустить `make bench-tools` в обычном Terminal. Все цели принимают `RESULTS=путь`,
при этом `bench-quick` добавляет к пути подкаталог `quick`.

**Графики и таблица**

```sh
python3 -m venv build/plot-venv
build/plot-venv/bin/python -m pip install -r scripts/benchmarks/requirements.txt
make plots PYTHON=build/plot-venv/bin/python
# Отчёт для быстрого профиля:
make plots RESULTS=results/quick PYTHON=build/plot-venv/bin/python
```

`report.md` объединяет доступные сравнения. Графики сохраняются в `benchmark.png`, `benchmark.svg`
и `operations-<набор>.png` / `.svg`. У `make plots` каталог по умолчанию — `results/full`.
Скрипту `scripts/benchmarks/plot.py` можно передать каталог замеров или отдельный CSV,
например `results/baseline/results.csv`. Параметр `--output` задаёт отдельный каталог для графиков.

**Очистка сборки**

```sh
make clean                            # Удалить build: бинарники, покрытие и Python-окружение
```
