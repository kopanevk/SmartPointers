#include "Console.h"
#include <smartpointers/ShrdPtr.h>
#include <smartpointers/UnqPtr.h>
#include <smartpointers/containers/ArraySequence.h>
#include <smartpointers/containers/ListSequence.h>

#include <istream>
#include <limits>
#include <ostream>
#include <sstream>
#include <string>

namespace {
    constexpr int maxItems = 20;
    struct EndInput {};
    struct CancelInput {};

    class Playground {
    public:
        Playground(std::istream& input, std::ostream& output) : input_(input), output_(output) {}

        void Run() {
            output_ << "\nИнтерактивная песочница\n"
                       "U1, U2 — единоличные владельцы; S1..S3 — совместные; A1, A2 — массивы.\n"
                       "Номер # отличает объект от его значения. Один # у нескольких владельцев — один объект.\n"
                       "Занятый получатель при создании, копировании или перемещении заменяется.\n"
                       "Индексы начинаются с 0. Массивы и контейнеры вмещают до 20 элементов.\n"
                       "Введите q вместо числа, чтобы отменить действие. 0 в меню — назад.\n";
            PrintState();
            try {
                while (true) {
                    output_ << "\nРазделы песочницы:\n"
                               "  1. UnqPtr: создать, изменить, переместить, освободить\n"
                               "  2. UnqPtr<T[]>: ввести массив и изменить элементы\n"
                               "  3. ShrdPtr: копии, общие значения и счётчик\n"
                               "  4. Контейнеры: добавить и удалить общих владельцев\n"
                               "  5. Показать всё состояние\n"
                               "  0. Закончить сессию и освободить её объекты\n";
                    try {
                        const int section = ReadInt("Раздел: ", 0, 5);
                        if (section == 0) break;
                        if (section == 5) PrintState();
                        else RunSection(section);
                    }
                    catch (const CancelInput&) { output_ << "Действие отменено.\n"; }
                }
            }
            catch (const EndInput&) { output_ << "\nВвод завершён.\n"; }
            output_ << "Сессия завершена. Освобождаем оставшиеся владения.\n";
        }

    private:
        struct Object {
            int id;
            int value;
            std::ostream& output;

            Object(int number, int initial, std::ostream& stream)
                : id(number), value(initial), output(stream) {
                output << "  + Создан объект #" << id << ": значение " << value << '\n';
            }
            ~Object() {
                output << "  - Уничтожен объект #" << id << ": значение " << value << '\n';
            }
        };

        std::istream& input_;
        std::ostream& output_;
        int nextId_ = 1;
        UnqPtr<Object> unique_[2];
        ShrdPtr<Object> shared_[3];
        UnqPtr<int[]> arrays_[2];
        MutableArraySequence<ShrdPtr<Object>> arrayContainer_;
        MutableListSequence<ShrdPtr<Object>> listContainer_;

        int ReadInt(const std::string& prompt,
                    int minimum = std::numeric_limits<int>::min(),
                    int maximum = std::numeric_limits<int>::max()) {
            while (true) {
                output_ << prompt << std::flush;
                std::string line;
                if (!std::getline(input_, line)) throw EndInput{};
                std::istringstream text(line);
                std::string word;
                text >> word >> std::ws;
                if (word == "q" && text.eof()) throw CancelInput{};
                text.clear();
                text.str(line);
                int value;
                if ((text >> value) && (text >> std::ws).eof() && value >= minimum && value <= maximum) {
                    return value;
                }
                output_ << "Введите целое число от " << minimum << " до " << maximum
                        << " или q для отмены.\n";
            }
        }

        void PrintObject(const Object* object) {
            if (object == nullptr) output_ << "пусто";
            else output_ << '#' << object->id << " = " << object->value;
        }

        void PrintContainer(const char* name, const Sequence<ShrdPtr<Object>>& container) {
            output_ << "  " << name << ": [";
            for (int i = 0; i < container.GetLength(); ++i) {
                if (i != 0) output_ << "; ";
                const auto& pointer = container.Get(i);
                output_ << i << ": ";
                PrintObject(pointer.Get());
                output_ << " (владельцев: " << pointer.UseCount() << ')';
            }
            output_ << "]\n";
        }

        void PrintState() {
            output_ << "\nСостояние:\n";
            for (int i = 0; i < 2; ++i) {
                output_ << "  U" << i + 1 << ": ";
                PrintObject(unique_[i].Get());
                output_ << '\n';
            }
            for (int i = 0; i < 3; ++i) {
                output_ << "  S" << i + 1 << ": ";
                PrintObject(shared_[i].Get());
                output_ << "; владельцев: " << shared_[i].UseCount() << '\n';
            }
            for (int i = 0; i < 2; ++i) {
                output_ << "  A" << i + 1 << ": [";
                for (int j = 0; j < arrays_[i].GetSize(); ++j) {
                    if (j != 0) output_ << ", ";
                    output_ << arrays_[i][j];
                }
                output_ << "]; размер: " << arrays_[i].GetSize() << '\n';
            }
            PrintContainer("Контейнер-массив", arrayContainer_);
            PrintContainer("Контейнер-список", listContainer_);
        }

        void RunSection(int section) {
            const char* menus[] = {
                "\nUnqPtr — копирование запрещено, владение можно передавать.\n"
                "  1. Создать или заменить объект\n  2. Изменить значение\n"
                "  3. Переместить U в другой U\n  4. Передать U в ShrdPtr\n"
                "  5. Освободить U (Reset)\n  6. Обменять U1 и U2\n",
                "\nМассивы UnqPtr<T[]>\n"
                "  1. Создать или заменить массив: ввести размер и элементы\n"
                "  2. Изменить элемент по индексу\n  3. Переместить массив\n"
                "  4. Освободить массив (Reset)\n  5. Обменять A1 и A2\n",
                "\nShrdPtr — копии разделяют объект и общий счётчик.\n"
                "  1. Создать или заменить объект\n  2. Скопировать S в другой S\n"
                "  3. Переместить S в другой S\n  4. Изменить общее значение\n"
                "  5. Сбросить одного владельца (Reset)\n",
                "\nКонтейнеры хранят копии ShrdPtr и продлевают жизнь объектов.\n"
                "  1. Добавить S в контейнер-массив\n  2. Удалить элемент массива по индексу\n"
                "  3. Добавить S в контейнер-список\n  4. Удалить первый элемент списка\n"
                "  5. Очистить выбранный контейнер\n  6. Изменить значение объекта через контейнер\n"
                "  7. Скопировать владельца из контейнера в S\n"
            };
            const int actionCounts[] = {6, 5, 5, 7};
            while (true) {
                output_ << menus[section - 1] << "  0. К разделам (состояние сохранится)\n";
                try {
                    const int action = ReadInt("Действие: ", 0, actionCounts[section - 1]);
                    if (action == 0) return;
                    if (section == 1) UniqueAction(action);
                    else if (section == 2) ArrayAction(action);
                    else if (section == 3) SharedAction(action);
                    else ContainerAction(action);
                }
                catch (const CancelInput&) { output_ << "Действие отменено.\n"; }
                catch (const std::out_of_range&) {
                    output_ << "Ошибка: индекс вне границ или контейнер пуст. Индексы начинаются с 0.\n";
                }
                catch (const std::invalid_argument& error) { output_ << "Ошибка: " << error.what() << '\n'; }
                catch (const std::logic_error&) {
                    output_ << "Ошибка: указатель пуст. Сначала создайте объект или передайте владение.\n";
                }
                catch (const std::exception& error) { output_ << "Ошибка: " << error.what() << '\n'; }
                PrintState();
            }
        }

        void UniqueAction(int action) {
            if (action == 6) {
                unique_[0].Swap(unique_[1]);
                return;
            }
            const int from = ReadInt("Указатель U (1..2): ", 1, 2) - 1;
            if (action == 1) {
                const int value = ReadInt("Значение объекта: ");
                unique_[from].Reset(new Object(nextId_++, value, output_));
            }
            else if (action == 2) {
                Object& object = *unique_[from];
                object.value = ReadInt("Новое значение: ");
            }
            else if (action == 3) {
                const int to = ReadInt("Получатель U (1..2): ", 1, 2) - 1;
                unique_[to] = std::move(unique_[from]);
            }
            else if (action == 4) {
                const int to = ReadInt("Получатель S (1..3): ", 1, 3) - 1;
                shared_[to] = ShrdPtr<Object>(std::move(unique_[from]));
            }
            else unique_[from].Reset();
        }

        void ArrayAction(int action) {
            if (action == 5) {
                arrays_[0].Swap(arrays_[1]);
                return;
            }
            const int from = ReadInt("Массив A (1..2): ", 1, 2) - 1;
            if (action == 1) {
                const int size = ReadInt("Количество элементов (0..20): ", 0, maxItems);
                auto incoming = UnqPtr<int[]>::MakeArray(size);
                for (int i = 0; i < size; ++i) {
                    incoming[i] = ReadInt("Элемент [" + std::to_string(i) + "]: ");
                }
                arrays_[from] = std::move(incoming);
            }
            else if (action == 2) {
                const int index = ReadInt("Индекс элемента: ");
                int& element = arrays_[from][index];
                element = ReadInt("Новое значение: ");
            }
            else if (action == 3) {
                const int to = ReadInt("Получатель A (1..2): ", 1, 2) - 1;
                arrays_[to] = std::move(arrays_[from]);
            }
            else arrays_[from].Reset();
        }

        void SharedAction(int action) {
            const int from = ReadInt("Указатель S (1..3): ", 1, 3) - 1;
            if (action == 1) {
                const int value = ReadInt("Значение объекта: ");
                shared_[from] = ShrdPtr<Object>(UnqPtr<Object>(new Object(nextId_++, value, output_)));
            }
            else if (action == 2 || action == 3) {
                const int to = ReadInt("Получатель S (1..3): ", 1, 3) - 1;
                if (action == 2) shared_[to] = shared_[from];
                else shared_[to] = std::move(shared_[from]);
            }
            else if (action == 4) {
                Object& object = *shared_[from];
                object.value = ReadInt("Новое значение: ");
            }
            else shared_[from].Reset();
        }

        void ContainerAction(int action) {
            if (action == 1 || action == 3) {
                const int slot = ReadInt("Источник S (1..3): ", 1, 3) - 1;
                if (!shared_[slot]) throw std::invalid_argument("Источник пуст: сначала создайте объект в S.");
                Sequence<ShrdPtr<Object>>& container = action == 1
                    ? static_cast<Sequence<ShrdPtr<Object>>&>(arrayContainer_)
                    : static_cast<Sequence<ShrdPtr<Object>>&>(listContainer_);
                if (container.GetLength() >= maxItems) {
                    throw std::invalid_argument("В контейнере уже 20 элементов. Сначала удалите один из них.");
                }
                container.Append(shared_[slot]);
            }
            else if (action == 2) {
                const int index = ReadInt("Индекс удаляемого элемента: ");
                arrayContainer_.RemoveAt(index);
            }
            else if (action == 4) listContainer_.RemoveFirst();
            else {
                const int kind = ReadInt("Контейнер (1 — массив, 2 — список): ", 1, 2);
                if (action == 5) {
                    if (kind == 1) {
                        while (arrayContainer_.GetLength() > 0) {
                            arrayContainer_.RemoveAt(arrayContainer_.GetLength() - 1);
                        }
                    }
                    else {
                        while (listContainer_.GetLength() > 0) listContainer_.RemoveFirst();
                    }
                    return;
                }
                const int index = ReadInt("Индекс элемента: ");
                const auto& pointer = kind == 1 ? arrayContainer_.Get(index) : listContainer_.Get(index);
                if (action == 6) pointer->value = ReadInt("Новое общее значение: ");
                else {
                    const int to = ReadInt("Получатель S (1..3): ", 1, 3) - 1;
                    shared_[to] = pointer;
                }
            }
        }
    };
}

void RunPlayground(std::istream& input, std::ostream& output) {
    Playground playground(input, output);
    playground.Run();
}
