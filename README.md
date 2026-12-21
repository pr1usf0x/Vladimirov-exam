# Task 2 

Привет 👋

Это одна из тасок Владимирова, конкретно с экзамена. В ходе экзамена за 3 часа предоставлялась возможность навайбкодить рабочий прототип с расширяемой архитектурой. Вот моя релаизация этой задачи 👇

# C++20 LIR

Учебное низкоуровневое представление для x86-64, AArch64 и RISC-V RV64. Проект строит инструкции из Ruby-описаний ISA, печатает их в ассемблерном виде и вычисляет живость физических регистров.

## Сборка и запуск

Нужны CMake 3.20+, компилятор C++20, Ruby и Git. При первой конфигурации нужен доступ к GitHub. CPM.cmake 0.42.0 подключает Boost 1.92.0 и, при включённых тестах, GoogleTest 1.18.0.

```sh
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
./build/debug/lir_demo

cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

Для проверки Clang с AddressSanitizer и UndefinedBehaviorSanitizer.

```sh
cmake -S . -B build/sanitized -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build/sanitized
ctest --test-dir build/sanitized --output-on-failure
./build/sanitized/lir_demo
```

## Структура

- `include/lir/lir.hpp` задаёт физические регистры, операнды, их метаданные и `Instruction<ISA>`. Инструкция хранит opcode и операнды. Мнемонику, роли и классы операндов она получает из статической таблицы тега ISA.
- `targets/*.rb` описывают ISA через `isa_dsl.rb`. CMake запускает `tools/generate_isa.rb` и создаёт `lir/targets.hpp` и заголовки отдельных ISA в каталоге сборки.
- `instruction_storage.hpp` задаёт арену, узлы и интрузивный список. `assembly_printer.hpp` выводит инструкцию через `writeAssembly(out, instruction)`.
- `liveness_analysis.hpp` вычисляет живость. Форматирование таблицы результатов находится в `examples/demo.cpp`.

### UML

- [Диаграмма классов](docs/uml/classes.svg) показывает типы, связи и владение памятью. [Исходник PlantUML](docs/uml/classes.puml)
- [Диаграмма компонентов](docs/uml/components.svg) показывает, как Ruby-описания превращаются в C++-данные и как ими пользуется программа. [Исходник PlantUML](docs/uml/components.puml)
- [Диаграмма последовательности](docs/uml/sequence.svg) показывает создание, анализ и печать инструкций в демо. [Исходник PlantUML](docs/uml/sequence.puml)

При установленном PlantUML можно отдельно сгенерировать SVG командой `plantuml -tsvg docs/uml/*.puml`.

## Ruby DSL

`register`, `registers` и `register_family` объявляют регистры. `register_class` задаёт допустимые регистры для операнда. В блоке `instruction` методы `read`, `write`, `read_write` и `immediate` объявляют явные операнды в порядке печати. `implicit_write` задаёт записи физических регистров, отсутствующих среди явных операндов. Опция цели `immediate_prefix` добавляет префикс перед константой, например `#` для AArch64.

Чтобы добавить трёхоперандный `sub`, вставьте этот блок в цель в `targets/AArch64.rb` и пересоберите проект. Генератор создаст фабрику `aarch64::sub(dst, lhs, rhs)`. Printer и Use/Def используют её метаданные автоматически.

```ruby
instruction :SUB64rr do
  mnemonic "sub"
  write :dst, :GPR64
  read  :lhs, :GPR64
  read  :rhs, :GPR64
end
```

Числовые ID архитектур, регистров и opcode назначаются генератором в порядке обхода описаний и действуют в пределах сгенерированного набора.

## Владение и живость

`InstructionArena<ISA>` владеет узлами со стабильными адресами. Узел хранит инструкцию, а `InstructionList<ISA>` связывает узлы и задаёт их порядок. Один узел может находиться в одном списке. `erase` отсоединяет узел, `splice` меняет его место в списках той же ISA. Все узлы нужно отсоединить до уничтожения арены, поэтому обычно арену объявляют перед списком. Представление `Instruction::operands()` заимствует память инструкции. При определении собственных метаданных C++ их строки, массивы и классы регистров должны жить столько же, сколько использующие их представления.

`uses()` и `defs()` возвращают стандартные множества регистров. Порядок задаётся парой из идентификатора архитектуры и локального номера регистра. Живость вычисляется обратным проходом.
LiveOut[i] = LiveIn[i + 1]
LiveIn[i]  = (LiveOut[i] \ Def[i]) ∪ Use[i]
```

Для последней инструкции `LiveOut` берётся из переданного пользователем `liveExit`. Сначала удаляются записи, затем добавляются чтения, поэтому операнд `ReadWrite` остаётся живым на входе. Результат возвращается в исходном порядке.

Проверки операндов конструктора действуют и в Release. Проверки нарушения контракта интрузивного списка зависят от assertions Boost. Assembly printer печатает учебное представление и допускает псевдоинструкции. Допустимость числа для конкретной машинной кодировки здесь не проверяется.
