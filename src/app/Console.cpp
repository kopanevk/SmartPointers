#include "Console.h"
#include "benchmarks/Benchmark.h"
#include <smartpointers/ShrdPtr.h>
#include <smartpointers/UnqPtr.h>
#include <smartpointers/containers/ArraySequence.h>
#include <smartpointers/containers/ListSequence.h>
#include "support/Tests.h"

#include <cstring>
#include <istream>
#include <ostream>
#include <string>

namespace {
    class Tracked {
    public:
        Tracked(int value, std::ostream& output) : value_(value), output_(&output) {
            *output_ << "  Создан объект " << value_ << '\n';
        }
        ~Tracked() { *output_ << "  Уничтожен объект " << value_ << '\n'; }
        int GetValue() const { return value_; }
    private:
        int value_;
        std::ostream* output_;
    };

    void DemoUnique(std::ostream& output) {
        output << "\nUnqPtr<T>: передача исключительного владения\n";
        auto first = UnqPtr<Tracked>(new Tracked(42, output));
        output << "  first -> " << first->GetValue() << '\n';
        UnqPtr<Tracked> second(std::move(first));
        output << "  После перемещения first пуст: " << (first ? "нет" : "да")
               << ", second -> " << second->GetValue() << '\n';
        output << "  Reset второго владельца:\n";
        second.Reset();

        struct Left { int left = 1; };
        struct Right { int right = 2; };
        struct Derived : Left, Right {
            std::ostream* output;
            explicit Derived(std::ostream& stream) : output(&stream) {}
            ~Derived() { *output << "  Деструктор Derived вызван через владельца Right\n"; }
        };
        output << "  Преобразование Derived -> Right, деструктор Right не виртуальный:\n";
        UnqPtr<Right> base(UnqPtr<Derived>(new Derived(output)));
        output << "  Поле базового класса: " << base->right << '\n';
        base.Reset();
    }

    void DemoArray(std::ostream& output) {
        output << "\nUnqPtr<T[]>: массив и границы\n";
        auto array = UnqPtr<int[]>::MakeArray(5);
        for (int i = 0; i < array.GetSize(); ++i) array[i] = (i + 1) * 10;
        output << "  Массив из " << array.GetSize() << " элементов:";
        for (int i = 0; i < array.GetSize(); ++i) output << ' ' << array[i];
        output << '\n';
        UnqPtr<int[]> moved(std::move(array));
        output << "  После перемещения: размер источника " << array.GetSize()
               << ", размер получателя " << moved.GetSize() << '\n';
        try {
            (void)moved[5];
        }
        catch (const std::out_of_range&) {
            output << "  Индекс 5 отклонён: допустимы индексы от 0 до 4\n";
        }
    }

    void DemoShared(std::ostream& output) {
        output << "\nShrdPtr<T>: одна группа совместного владения\n";
        auto unique = UnqPtr<Tracked>(new Tracked(7, output));
        ShrdPtr<Tracked> first(std::move(unique));
        output << "  UnqPtr пуст: " << (unique ? "нет" : "да")
               << ", владельцев: " << first.UseCount() << '\n';
        auto second = first;
        ShrdPtr<const Tracked> constant = second;
        output << "  После двух копирований, включая const: " << first.UseCount() << '\n';
        second.Reset();
        output << "  После Reset одной копии: " << first.UseCount() << '\n';
        first.Reset();
        output << "  Последний владелец: " << constant.UseCount()
               << ", значение: " << constant->GetValue() << '\n';
        output << "  Reset последнего владельца:\n";
        constant.Reset();
    }

    void PrintSequence(const Sequence<int>& sequence, std::ostream& output) {
        UnqPtr<IEnumerator<int>> iterator(sequence.GetEnumerator());
        output << '[';
        bool first = true;
        while (iterator->MoveNext()) {
            if (!first) output << ", ";
            output << iterator->GetCurrent();
            first = false;
        }
        output << ']';
    }

    void DemoContainers(std::ostream& output) {
        output << "\nКонтейнеры на умных указателях\n";
        auto object = ShrdPtr<Tracked>(UnqPtr<Tracked>(new Tracked(100, output)));
        MutableArraySequence<ShrdPtr<Tracked>> array;
        MutableListSequence<ShrdPtr<Tracked>> list;
        array.Append(object);
        list.Append(object);
        output << "  Объект в ArraySequence, ListSequence и внешней переменной: "
               << object.UseCount() << " владельца\n";
        object.Reset();
        output << "  Внешняя переменная очищена; объект жив, владельцев: "
               << array.GetFirst().UseCount() << '\n';
        array.RemoveAt(0);
        output << "  Элемент массива удалён; в списке осталось "
               << list.GetFirst().UseCount() << " владение\n";
        list.RemoveFirst();

        int items[] = {1, 2, 3};
        UnqPtr<Sequence<int>> mutableSequence(new MutableArraySequence<int>(items, 3));
        Sequence<int>* same = mutableSequence->Append(4);
        output << "  Mutable изменяет тот же контейнер: "
               << (same == mutableSequence.Get() ? "да " : "нет ");
        PrintSequence(*mutableSequence, output);
        output << '\n';
        UnqPtr<Sequence<int>> immutable(new ImmutableListSequence<int>(items, 3));
        UnqPtr<Sequence<int>> changed(immutable->Append(4));
        output << "  Immutable сохраняет исходный контейнер: ";
        PrintSequence(*immutable, output);
        output << "; результат Append: ";
        PrintSequence(*changed, output);
        output << '\n';
    }

    std::string Trim(const std::string& value) {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
    }
}

void RunDemo(const char* name, std::ostream& output) {
    struct Demo { const char* name; void (*run)(std::ostream&); };
    const Demo demos[] = {
        {"unq", DemoUnique}, {"array", DemoArray},
        {"shared", DemoShared}, {"containers", DemoContainers}
    };
    bool found = false;
    for (const Demo& demo : demos) {
        if (std::strcmp(name, "all") != 0 && std::strcmp(name, demo.name) != 0) continue;
        demo.run(output);
        found = true;
    }
    if (!found) throw std::invalid_argument("Unknown demo; use all, unq, array, shared or containers");
}

void RunConsole(std::istream& input, std::ostream& output) {
    while (true) {
        output << "\nУмные указатели — вариант 2\n"
                  "  1. Демо UnqPtr: владение и полиморфизм\n"
                  "  2. Демо UnqPtr<T[]>: массивы\n"
                  "  3. Демо ShrdPtr: совместное владение\n"
                  "  4. Демо контейнеров и времени жизни объектов\n"
                  "  5. Все демонстрации\n"
                  "  6. Все функциональные тесты\n"
                  "  7. Быстрые замеры: до 10 000 объектов\n"
                  "  8. Полные замеры: до 1 000 000 объектов\n"
                  "  9. Песочница: свои значения, перемещение и удаление\n"
                  "  0. Выход\nВаш выбор: " << std::flush;
        std::string line;
        if (!std::getline(input, line)) return;
        const std::string choice = Trim(line);
        if (choice == "0") return;
        try {
            if (choice == "1") RunDemo("unq", output);
            else if (choice == "2") RunDemo("array", output);
            else if (choice == "3") RunDemo("shared", output);
            else if (choice == "4") RunDemo("containers", output);
            else if (choice == "5") RunDemo("all", output);
            else if (choice == "6") {
                if (Test::RunAllTests() != 0) output << "Есть ошибки: смотрите строки FAIL.\n";
            }
            else if (choice == "7" || choice == "8") {
                BenchmarkOptions options;
                if (choice == "7") {
                    options.maxObjects = 10000;
                    options.rounds = 3;
                    options.outputDirectory = "results/quick";
                }
                RunBenchmark(options, output);
                output << "Графики: python3 scripts/benchmarks/plot.py " << options.outputDirectory << '\n';
            }
            else if (choice == "9") RunPlayground(input, output);
            else output << "Нет такого пункта. Введите число от 0 до 9.\n";
        }
        catch (const std::exception& error) {
            output << "Ошибка: " << error.what() << '\n';
        }
    }
}

void PrintHelp(std::ostream& output) {
    output << "Запуск без аргументов открывает меню.\n"
              "  --play: интерактивная песочница со своими значениями\n"
              "  --demo [all|unq|array|shared|containers]\n"
              "  --test [unq|array|shared|integration|heap]\n"
              "  --bench [--quick|--full] [--max N] [--rounds N]\n"
              "          [--suite all|lifecycle|unq|array|shared|containers]\n"
              "          [--memory-limit-mib N] [--output DIR]\n"
              "  --bench --list\n"
              "  --help\n\n"
              "Бенчмарк по умолчанию: до 10^6 объектов, 5 раундов, лимит 512 MiB.\n"
              "--quick: до 10^4 объектов, 3 раунда, results/quick.\n"
              "--max допускает 1..10^8; --rounds: 1..30; лимит: 1..65536 MiB.\n"
              "CSV и параметры запуска сохраняются в DIR (по умолчанию results/full).\n"
              "Графики: python3 scripts/benchmarks/plot.py DIR\n";
}
