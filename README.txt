Лабы по ОС, вариант 13

lab2: каналы. 19.10.2026 21:23:44 МСК.
lab3: потоки. 20.10.2026 22:18:43 МСК.
lab4: mmap. 04.11.2026 22:24:16 МСК.
lab5: динамические библиотеки. 02.12.2026 22:08:41 МСК.

Сборка:
cmake -S . -B build
cmake --build build

Запуск:
./build/lab2/parent
./build/lab3/lab3 -t 4 < lab3/input.txt
./build/lab4/lab4 < lab4/input.txt
./build/lab5/lab5_linked < lab5/input.txt
(cd build/lab5 && ./lab5_dynamic) < lab5/input.txt
