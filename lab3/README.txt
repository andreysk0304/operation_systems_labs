Лаба 3, вариант 13
20.10.2026 22:18:43 МСК

Свёртка матрицы в несколько потоков. Число потоков задаётся через -t.

Сборка и запуск из папки osi:
cmake -S . -B build
cmake --build build --target lab3
./build/lab3/lab3 -t 4 < lab3/input.txt
